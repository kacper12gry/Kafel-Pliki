#include "fileops.h"
#include "translator.h"
#include "folderlook.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

#include <cerrno>
#include <cstdlib>
#include <functional>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <thread>
#include <unistd.h>

namespace {

QByteArray enc(const QString &p) { return QFile::encodeName(p); }
QString why(int e) { return QString::fromLocal8Bit(std::strerror(e)); }
bool stats(const QString &p, struct stat *st) { return ::lstat(enc(p).constData(), st) == 0; }
bool exists(const QString &p) { struct stat st; return stats(p, &st); }
QString join(const QString &dir, const QString &name) { return dir.endsWith(QLatin1Char('/')) ? dir + name : dir + QLatin1Char('/') + name; }
QString nameOf(const QString &p) { return p.section(QLatin1Char('/'), -1); }
QString dirOf(const QString &p) { const QString d = p.section(QLatin1Char('/'), 0, -2); return d.isEmpty() ? QStringLiteral("/") : d; }
QString cleaned(const QString &p) { return QDir::cleanPath(p); }

// 0 albo errno; EEXIST, gdy nazwa zajęta – nigdy nie zastępuje
int renameNew(const QString &from, const QString &to)
{
    const QByteArray a = enc(from), b = enc(to);
    if (::renameat2(AT_FDCWD, a.constData(), AT_FDCWD, b.constData(), RENAME_NOREPLACE) == 0) return 0;
    if (errno != EINVAL && errno != ENOSYS) return errno;
    // system plików bez RENAME_NOREPLACE (część FUSE i sieciowych). EINVAL to także katalog do własnego środka – zwykłe
    // rename odpowie tak samo
    if (exists(to)) return EEXIST;
    return ::rename(a.constData(), b.constData()) == 0 ? 0 : errno;
}

QStringList namesIn(const QString &dir, int *error)
{
    QStringList out;
    *error = 0;
    DIR *d = ::opendir(enc(dir).constData());
    if (!d) { *error = errno; return out; }
    errno = 0;
    while (dirent *e = ::readdir(d)) {
        if (!std::strcmp(e->d_name, ".") || !std::strcmp(e->d_name, "..")) continue;
        out << QFile::decodeName(e->d_name);
        errno = 0;
    }
    *error = errno;
    ::closedir(d);
    return out;
}

// Czego nie wolno ruszyć jako całości
bool untouchable(const QString &p)
{
    const QString c = cleaned(p);
    return c.isEmpty() || !c.startsWith(QLatin1Char('/')) || c == QLatin1String("/") || c == cleaned(QDir::homePath());
}

} // namespace

// ================= praca w wątku =================

class FileOps::Worker
{
public:
    Worker(FileOps *ops, const Job &job) : q(ops), m_job(job) { m_clock.start(); }

    void run()
    {
        switch (m_job.kind) {
        case Copy:
        case Move: transferAll(); break;
        case Trash: trashAll(); break;
        case Delete:
            m_title = tl("Usuwanie");
            for (const QString &p : m_job.paths) {
                if (stopped()) break;
                if (untouchable(p)) { fail(p, tl("tego katalogu nie można usunąć")); continue; }
                erase(cleaned(p));
                if (!exists(cleaned(p))) forgetTrashed(cleaned(p));
            }
            break;
        case EmptyTrash: {
            m_title = tl("Opróżnianie kosza");
            for (const QString &bin : QStringList(trashDir()) + diskTrashDirs()) for (const char *sub : { "/files", "/info" }) {
                int err = 0;
                const QString dir = bin + QLatin1String(sub);
                for (const QString &n : namesIn(dir, &err)) {
                    if (stopped()) return;
                    erase(join(dir, n));
                }
            }
            break;
        }
        case Extract:
            m_title = tl("Wypakowywanie");
            for (const QString &p : m_job.paths) if (!stopped()) extractOne(cleaned(p));
            break;
        case Compress: compressAll(); break;
        case Restore:
            m_title = tl("Przywracanie z kosza");
            for (const QString &p : m_job.paths) if (!stopped()) restoreOne(p);
            break;
        case Undo:
            m_title = tl("Cofanie");
            for (auto it = m_job.undo.crbegin(); it != m_job.undo.crend() && !stopped(); ++it) back(*it);
            break;
        }
    }

    QStringList results, errors;
    QList<Moved> moved;

private:
    bool m_locked = false;                                      // ostatnie narzędzie trafiło na szyfrowanie
    QString m_password;                                         // ostatnio podane
    bool stopped() const { return !m_cleaning && (m_job.id <= q->m_cancelled || q->m_quit); }
    void fail(const QString &path, const QString &reason) { errors << QStringLiteral("%1: %2").arg(nameOf(path), reason); }

    void tick(const QString &name, bool now = false)
    {
        if (!now && m_clock.elapsed() < 80) return;
        m_clock.restart();
        const double p = m_total > 0 ? qMin(1.0, double(m_done) / double(m_total)) : -1;
        QMetaObject::invokeMethod(q, [o = q, t = m_title, name, p] { o->report(t, name, p); }, Qt::QueuedConnection);
    }

    void measure(const QString &path)
    {
        struct stat st;
        if (stopped() || !stats(path, &st)) return;
        if (S_ISREG(st.st_mode)) m_total += st.st_size;
        else if (S_ISDIR(st.st_mode)) {
            int e = 0;
            for (const QString &n : namesIn(path, &e)) measure(join(path, n));
        }
        tick(nameOf(path));
    }

    // ---------- kopiowanie i przenoszenie ----------
    void transferAll()
    {
        const bool move = m_job.kind == Move;
        m_title = move ? tl("Przenoszenie") : tl("Kopiowanie");
        tick(QString(), true);
        struct stat to;
        if (::stat(enc(m_job.dir).constData(), &to) != 0 || !S_ISDIR(to.st_mode)) {
            fail(m_job.dir, tl("to nie jest katalog"));
            return;
        }
        for (const QString &p : m_job.paths) {      // przeniesienie na tym samym dysku nie kopiuje treści
            struct stat st;
            if (!move || (stats(p, &st) && st.st_dev != to.st_dev)) measure(p);
        }
        const QString realDir = QFileInfo(m_job.dir).canonicalFilePath();
        for (const QString &raw : m_job.paths) {
            if (stopped()) return;
            const QString p = cleaned(raw);
            struct stat st;
            if (!stats(p, &st)) { fail(p, why(errno)); continue; }
            if (move && untouchable(p)) { fail(p, tl("tego katalogu nie można przenieść")); continue; }
            if (S_ISDIR(st.st_mode)) {
                const QString real = QFileInfo(p).canonicalFilePath();
                if (realDir == real || realDir.startsWith(real + QLatin1Char('/'))) {
                    fail(p, tl("katalogu nie można umieścić w nim samym"));
                    continue;
                }
            }
            const QString result = transfer(p, m_job.dir, move, true);
            if (result.isEmpty()) continue;
            results << result;
            if (move && !exists(p)) { forgetTrashed(p); moved << Moved { result, p, false }; }
        }
    }

    // Zajęta nazwa: Skip / Replace / KeepBoth / Cancel; „dla wszystkich” osobno dla katalogów i plików
    int ask(const QString &src, const struct stat &s, const QString &target, const struct stat &t)
    {
        const bool folders = S_ISDIR(s.st_mode) && S_ISDIR(t.st_mode);
        const bool canReplace = folders || (!S_ISDIR(s.st_mode) && !S_ISDIR(t.st_mode));
        int &remembered = folders ? m_foldersAnswer : m_filesAnswer;
        if (remembered >= 0 && (remembered != Replace || canReplace)) return remembered;
        const QVariantMap info {
            { QStringLiteral("name"), nameOf(src) }, { QStringLiteral("dir"), dirOf(target) },
            { QStringLiteral("bothFolders"), folders }, { QStringLiteral("canReplace"), canReplace },
            { QStringLiteral("sourceSize"), qint64(s.st_size) }, { QStringLiteral("targetSize"), qint64(t.st_size) },
            { QStringLiteral("sourceTime"), QDateTime::fromSecsSinceEpoch(s.st_mtime) },
            { QStringLiteral("targetTime"), QDateTime::fromSecsSinceEpoch(t.st_mtime) },
        };
        QMutexLocker lock(&q->m_mutex);
        q->m_answer = -1;
        QMetaObject::invokeMethod(q, [o = q, info] { emit o->conflict(info); }, Qt::QueuedConnection);
        while (q->m_answer < 0 && !stopped()) q->m_answered.wait(&q->m_mutex, 200);
        int a = stopped() ? int(Cancel) : q->m_answer;
        if (a == Replace && !canReplace) a = Skip;
        if (q->m_forAll && a != Cancel) remembered = a;
        if (a == Cancel) q->m_cancelled = qMax(int(q->m_cancelled), m_job.id);     // tylko ta praca, nie następne w kolejce
        return a;
    }

    // Jeden element do katalogu dir. Zwraca ścieżkę celu albo "" (pominięty, błąd).
    QString transfer(const QString &src, const QString &dir, bool move, bool top)
    {
        if (stopped()) return {};
        struct stat s;
        if (!stats(src, &s)) { fail(src, why(errno)); return {}; }
        tick(nameOf(src));
        QString target = join(dir, nameOf(src));
        bool replace = false;
        for (;;) {
            struct stat t;
            if (stats(target, &t)) {
                if (s.st_dev == t.st_dev && s.st_ino == t.st_ino) {         // ten sam plik (kopia w tym samym katalogu)
                    if (move) return top ? QString() : target;
                    target = join(dir, freeName(dir, nameOf(src)));
                    continue;
                }
                const int a = ask(src, s, target, t);
                if (a == Skip || a == Cancel) { m_done += S_ISREG(s.st_mode) ? s.st_size : 0; return {}; }
                if (a == KeepBoth) { target = join(dir, freeName(dir, nameOf(src))); replace = false; continue; }
                if (S_ISDIR(s.st_mode)) return merge(src, s, target, move, false) ? target : QString();
                replace = true;
            } else replace = false;

            int e;
            if (move) {
                e = replace ? (::rename(enc(src).constData(), enc(target).constData()) == 0 ? 0 : errno) : renameNew(src, target);
                if (e == 0) return target;
                if (e == EEXIST && !replace) continue;                      // ktoś zajął nazwę w międzyczasie – pytamy
                if (e != EXDEV) { fail(src, why(e)); return {}; }
            }
            if (S_ISDIR(s.st_mode)) {
                if (::mkdir(enc(target).constData(), 0700) != 0) {
                    if (errno == EEXIST) continue;
                    fail(src, why(errno));
                    return {};
                }
                FolderLook::copy(src, target);
                return merge(src, s, target, move, true) ? target : QString();
            }
            e = S_ISREG(s.st_mode) ? copyFile(src, s, target, replace, move)
              : S_ISLNK(s.st_mode) ? copyLink(src, target, replace) : EOPNOTSUPP;
            if (e == EEXIST && !replace) continue;
            if (e == ECANCELED) return {};
            if (e != 0) {
                fail(src, e == EOPNOTSUPP ? tl("plików specjalnych nie kopiuję") : why(e));
                return {};
            }
            if (move && ::unlink(enc(src).constData()) != 0) fail(src, tl("skopiowany, ale źródła nie da się usunąć – ") + why(errno));
            return target;
        }
    }

    // Zawartość katalogu do istniejącego celu. Przy przenoszeniu źródłowy katalog znika tylko pusty (rmdir).
    bool merge(const QString &src, const struct stat &s, const QString &target, bool move, bool fresh)
    {
        int e = 0;
        const QStringList names = namesIn(src, &e);
        if (e) fail(src, why(e));
        for (const QString &n : names) transfer(join(src, n), target, move, false);
        if (fresh) {
            const QByteArray t = enc(target);
            ::chmod(t.constData(), s.st_mode & 07777);
            const timespec times[2] = { s.st_atim, s.st_mtim };
            ::utimensat(AT_FDCWD, t.constData(), times, 0);
        }
        if (move && !stopped() && !e) ::rmdir(enc(src).constData());        // niepusty (pominięte, błędy) zostaje
        return true;
    }

    int place(const QByteArray &tmp, const QString &target, bool replace)
    {
        const int e = replace ? (::rename(tmp.constData(), enc(target).constData()) == 0 ? 0 : errno)
                              : renameNew(QFile::decodeName(tmp), target);
        if (e) ::unlink(tmp.constData());
        return e;
    }

public:
    static QByteArray tempName(const QString &target)
    {
        return enc(join(dirOf(target), QStringLiteral(".kafel-%1-%2.part").arg(::getpid()).arg(++m_temp)));
    }
private:

    int copyFile(const QString &src, const struct stat &s, const QString &target, bool replace, bool sync)
    {
        const int in = ::open(enc(src).constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
        if (in < 0) return errno;
        const QByteArray tmp = tempName(target);
        const int out = ::open(tmp.constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (out < 0) { const int e = errno; ::close(in); return e == EEXIST ? EIO : e; }
        char none[32];
        const bool phone = ::fgetxattr(out, kSent, none, sizeof none) > 0;
        int e = pump(in, out, nameOf(src), phone ? 10 : 1);
        if (!e) {
            ::fchmod(out, s.st_mode & 0777);                                // bez setuid/setgid
            const timespec times[2] = { s.st_atim, s.st_mtim };
            ::futimens(out, times);
        }
        ::close(in);
        const auto finish = [&] {
            if (!e && sync && ::fsync(out) != 0) e = errno;                 // zaraz usuniemy źródło
            if (::close(out) != 0 && !e) e = errno;
        };
        if (phone && !e) sending(tmp, nameOf(src), s.st_size, finish); else finish();
        if (e) { ::unlink(tmp.constData()); return e; }
        return place(tmp, target, replace);
    }

    // Telefon dostaje plik dopiero przy zamknięciu (kafel-mtp), a to trwa najdłużej: zapis do bufora na dysku liczy się za
    // jedną dziesiątą pliku, reszta przybywa z tym, co naprawdę poszło kablem.
    static constexpr const char *kSent = "user.kafel.sent";
    void sending(const QByteArray &file, const QString &name, qint64 size, const std::function<void()> &finish)
    {
        const qint64 before = m_done, rest = size - size / 10;
        std::atomic_bool over { false };
        QMutex mutex;
        QWaitCondition wake;
        std::thread watch([&] {                                             // ten wątek stoi w tym czasie w close()
            QMutexLocker l(&mutex);
            while (!over) {
                wake.wait(&mutex, 200);
                if (over) break;
                char b[32] = {};
                l.unlock();
                const bool ok = ::getxattr(file.constData(), kSent, b, sizeof b - 1) > 0;
                l.relock();
                if (ok && size > 0) m_done = qMax(m_done, before + qint64(double(rest) * qMin(1.0, std::atof(b) / double(size))));
                tick(name);
            }
        });
        finish();
        { QMutexLocker l(&mutex); over = true; }
        wake.wakeAll();
        watch.join();
        m_done = before + rest;
    }

    int pump(int in, int out, const QString &name, int part = 1)
    {
        bool kernel = true, any = false;
        QByteArray buf;
        for (;;) {
            if (stopped()) return ECANCELED;
            ssize_t n;
            if (kernel) {                                                   // btrfs, xfs: bez przepisywania danych
                n = ::copy_file_range(in, nullptr, out, nullptr, 16 << 20, 0);
                if (n < 0 && errno == EINTR) continue;
                if ((n < 0 && errno != ENOSPC && errno != EIO && errno != EDQUOT) || (n == 0 && !any)) { kernel = false; continue; }
                if (n < 0) return errno;
            } else {
                if (buf.isEmpty()) buf.resize(1 << 20);
                n = ::read(in, buf.data(), size_t(buf.size()));
                if (n < 0 && errno == EINTR) continue;
                if (n < 0) return errno;
                for (ssize_t w = 0; w < n;) {
                    const ssize_t k = ::write(out, buf.constData() + w, size_t(n - w));
                    if (k < 0 && errno == EINTR) continue;
                    if (k < 0) return errno;
                    w += k;
                }
            }
            if (n == 0) return 0;
            any = true;
            m_done += n / part;
            tick(name);
        }
    }

    int copyLink(const QString &src, const QString &target, bool replace)
    {
        QByteArray to(4096, 0);
        const ssize_t n = ::readlink(enc(src).constData(), to.data(), size_t(to.size()));
        if (n < 0) return errno;
        if (n == to.size()) return ENAMETOOLONG;
        to.truncate(n);
        const QByteArray tmp = tempName(target);
        if (::symlink(to.constData(), tmp.constData()) != 0) return errno;
        return place(tmp, target, replace);
    }

    // ---------- usuwanie ----------
    void erase(const QString &path)
    {
        const QByteArray dir = enc(dirOf(path)), name = enc(nameOf(path));
        const int fd = ::open(dir.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (fd < 0) { fail(path, why(errno)); return; }
        struct stat st;
        if (::fstatat(fd, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) fail(path, why(errno));
        else {
            struct stat parent;
            // punkt montowania (pendrive, udział sieciowy) nie jest katalogiem do skasowania
            if (S_ISDIR(st.st_mode) && ::fstat(fd, &parent) == 0 && parent.st_dev != st.st_dev)
                fail(path, tl("to osobny dysk albo wolumin – nie usuwam"));
            else eraseAt(fd, name, st, path);
        }
        ::close(fd);
    }

    bool eraseAt(int parent, const QByteArray &name, const struct stat &st, const QString &path)
    {
        if (stopped()) return false;
        tick(nameOf(path));
        if (!S_ISDIR(st.st_mode)) {
            if (::unlinkat(parent, name.constData(), 0) == 0) return true;
            fail(path, why(errno));
            return false;
        }
        const int fd = ::openat(parent, name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) { fail(path, why(errno)); return false; }
        DIR *d = ::fdopendir(fd);
        if (!d) { fail(path, why(errno)); ::close(fd); return false; }
        QList<QByteArray> names;
        while (dirent *e = ::readdir(d))
            if (std::strcmp(e->d_name, ".") && std::strcmp(e->d_name, "..")) names << QByteArray(e->d_name);
        bool ok = true;
        for (const QByteArray &n : std::as_const(names)) {
            struct stat c;
            const QString child = join(path, QFile::decodeName(n));
            if (::fstatat(fd, n.constData(), &c, AT_SYMLINK_NOFOLLOW) != 0) { fail(child, why(errno)); ok = false; }
            else if (c.st_dev != st.st_dev && S_ISDIR(c.st_mode)) { fail(child, tl("to osobny dysk albo wolumin – nie usuwam")); ok = false; }
            else ok = eraseAt(fd, n, c, child) && ok;
        }
        ::closedir(d);
        if (!ok || stopped()) return false;
        if (::unlinkat(parent, name.constData(), AT_REMOVEDIR) == 0) return true;
        fail(path, why(errno));
        return false;
    }

    // ---------- archiwa ----------
    // Program bez powłoki i bez terminala; hasło (gdy jest) dostaje na wejściu. Zwraca "" albo opis błędu.
    QString tool(const QString &program, const QStringList &args, const QString &dir, int warningCode = 0, const QString &password = {})
    {
        QProcess p;
        m_locked = false;
        p.setWorkingDirectory(dir);
        if (password.isEmpty()) p.setStandardInputFile(QProcess::nullDevice());
        p.setStandardOutputFile(QProcess::nullDevice());
        p.setChildProcessModifier([] { ::setsid(); });
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
        p.setProcessEnvironment(env);
        p.start(program, args);
        if (!p.waitForStarted()) return tl("brak programu „%1”").arg(program);
        if (!password.isEmpty()) {
            const QByteArray line = password.toUtf8() + '\n';
            p.write(line + line);                                       // drugi raz: powtórzenie przy tworzeniu
            p.closeWriteChannel();
        }
        QByteArray err;
        while (!p.waitForFinished(150)) {
            err += p.readAllStandardError();
            if (err.size() > 65536) err = err.right(8192);
            tick(m_detail, true);
            if (p.state() == QProcess::NotRunning) break;
            if (stopped()) {
                p.terminate();
                if (!p.waitForFinished(1500)) { p.kill(); p.waitForFinished(1500); }
                return tl("przerwano");
            }
        }
        err += p.readAllStandardError();
        if (p.exitStatus() == QProcess::NormalExit && (p.exitCode() == 0 || p.exitCode() == warningCode)) return {};
        const QString e = QString::fromUtf8(err).trimmed();
        if (e.contains(QLatin1String("password"), Qt::CaseInsensitive) || e.contains(QLatin1String("encrypted"), Qt::CaseInsensitive)) {
            m_locked = true;
            return tl("archiwum jest chronione hasłem");
        }
        return e.isEmpty() ? tl("„%1” zakończył się błędem %2").arg(program).arg(p.exitCode()) : e.section(QLatin1Char('\n'), -1).left(200);
    }

    static QString have(const char *program) { return QStandardPaths::findExecutable(QLatin1String(program)); }

    // tar sam woła program kompresujący; bez niego jego komunikat nic nie mówi
    static QString missing(const QString &lower)
    {
        const char *p = lower.endsWith(QLatin1String("zst")) ? "zstd" : lower.endsWith(QLatin1String("xz")) ? "xz"
                      : lower.endsWith(QLatin1String("bz2")) ? "bzip2" : lower.endsWith(QLatin1String("gz")) ? "gzip" : nullptr;
        return p && have(p).isEmpty() ? tl("brak programu „%1”").arg(QLatin1String(p)) : QString();
    }

    // Pytanie do okna; "" – zrezygnowano z tego archiwum
    QString askPassword(const QString &name, bool wrong)
    {
        QMutexLocker lock(&q->m_mutex);
        q->m_given = false;
        QMetaObject::invokeMethod(q, [o = q, name, wrong] { emit o->passwordNeeded(name, wrong); }, Qt::QueuedConnection);
        while (!q->m_given && !stopped()) q->m_answered.wait(&q->m_mutex, 200);
        return stopped() ? QString() : std::exchange(q->m_password, {});
    }

public:
    static QString sevenZip() { return !have("7z").isEmpty() ? QStringLiteral("7z") : !have("7zz").isEmpty() ? QStringLiteral("7zz") : QString(); }

private:
    QString unpack(const QString &archive, const QString &stage, const QString &password)
    {
        const QString n = nameOf(archive).toLower();
        const bool tar = n.contains(QLatin1String(".tar")) || n.endsWith(QLatin1String(".tgz")) || n.endsWith(QLatin1String(".tbz2")) || n.endsWith(QLatin1String(".txz"));
        if (tar) {
            const QString e = missing(n);
            return !e.isEmpty() ? e : tool(QStringLiteral("tar"), { QStringLiteral("--force-local"), QStringLiteral("--no-same-owner"), QStringLiteral("-xf"), archive }, stage);
        }
        // samo „-p” bez wartości (i bez „-p-”) każe unrar zapytać; 7z pyta, gdy „-p” nie ma wcale
        if (n.endsWith(QLatin1String(".rar")) && !have("unrar").isEmpty())
            return tool(QStringLiteral("unrar"), { QStringLiteral("x"), password.isEmpty() ? QStringLiteral("-p-") : QStringLiteral("-p"), QStringLiteral("-y"), QStringLiteral("--"), archive }, stage, 0, password);
        if (const QString z = sevenZip(); !z.isEmpty()) {       // 7z zna też nazwy zip w starych kodowaniach
            QStringList args { QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("--"), archive };
            if (password.isEmpty()) args.insert(2, QStringLiteral("-p"));
            return tool(z, args, stage, 0, password);
        }
        if (n.endsWith(QLatin1String(".zip"))) {
            const QString e = tool(QStringLiteral("unzip"), { QStringLiteral("-q"), QStringLiteral("-o"), archive }, stage, 1);
            return std::exchange(m_locked, false) ? tl("do archiwum z hasłem potrzebny jest program 7z") : e;
        }
        return tl("do tego archiwum potrzebny jest program 7z");
    }

    void extractOne(const QString &archive)
    {
        m_detail = nameOf(archive);
        tick(m_detail, true);
        const QString stage = QFile::decodeName(tempName(join(m_job.dir, QStringLiteral("x"))));
        if (::mkdir(enc(stage).constData(), 0700) != 0) { fail(archive, why(errno)); return; }
        QString e = unpack(archive, stage, {});
        // zaszyfrowane: najpierw hasło, które pasowało do poprzedniego archiwum, potem pytanie – aż do skutku albo rezygnacji
        for (bool own = false, first = !m_password.isEmpty(); m_locked && !stopped(); first = false) {
            if (!first) {
                tick(m_detail, true);
                m_password = askPassword(nameOf(archive), own);
                if (m_password.isEmpty()) { clean(stage); return; }
                own = true;
            }
            clean(stage);                                       // po złym haśle zostają puste pliki
            if (::mkdir(enc(stage).constData(), 0700) != 0) { fail(archive, why(errno)); return; }
            e = unpack(archive, stage, m_password);
        }

        int err = 0;
        const QStringList top = namesIn(stage, &err);
        if (e.isEmpty() && top.isEmpty()) e = tl("archiwum jest puste");
        if (!e.isEmpty()) {
            if (!stopped()) fail(archive, e);
            clean(stage);
            return;
        }
        // jeden element w środku trafia wprost, kilka – do katalogu o nazwie archiwum
        QString base = nameOf(archive);
        for (int dot; (dot = int(base.lastIndexOf(QLatin1Char('.')))) > 0;) {
            const QString ext = base.mid(dot + 1).toLower();
            base.truncate(dot);
            if (!base.endsWith(QLatin1String(".tar"), Qt::CaseInsensitive) || ext == QLatin1String("tar")) break;
        }
        const bool one = top.size() == 1;
        const QString from = one ? join(stage, top.first()) : stage;
        struct stat st;
        if (stats(from, &st) && S_ISDIR(st.st_mode)) ::chmod(enc(from).constData(), one ? (st.st_mode & 0777) | 0700 : 0755);
        QString name = one ? top.first() : base;
        for (int i = 0; i < 50; ++i) {
            const int k = renameNew(from, join(m_job.dir, name));
            if (k == 0) { results << join(m_job.dir, name); break; }
            if (k != EEXIST) { fail(archive, why(k)); break; }
            name = freeName(m_job.dir, one ? top.first() : base);
        }
        if (one || exists(stage)) clean(stage);
    }

    // sprzątanie po sobie działa także po „Przerwij”
    void clean(const QString &stage)
    {
        const QStringList before = errors;
        m_cleaning = true;
        if (exists(stage)) erase(stage);
        m_cleaning = false;
        errors = before;
    }

    void compressAll()
    {
        m_title = tl("Pakowanie");
        const QString target = cleaned(m_job.dir), dir = dirOf(target), name = nameOf(target);
        m_detail = name;
        tick(m_detail, true);
        if (const QString e = archiveError(name, m_job.password); !e.isEmpty()) { fail(target, e); return; }
        QStringList names;
        const QString from = dirOf(cleaned(m_job.paths.first()));
        for (const QString &p : m_job.paths) {
            if (dirOf(cleaned(p)) != from) { fail(p, tl("pakować można pliki z jednego katalogu")); return; }
            names << QStringLiteral("./") + nameOf(cleaned(p));             // nazwa od „-” nie stanie się opcją
        }
        const QString lower = name.toLower();
        // rozszerzenie zostaje: zip i tar rozpoznają po nim format
        const QString ext = lower.endsWith(QLatin1String(".zip")) ? QStringLiteral(".zip") : lower.endsWith(QLatin1String(".7z")) ? QStringLiteral(".7z") : lower.mid(lower.lastIndexOf(QLatin1String(".tar")));
        const QString tmp = QFile::decodeName(tempName(target)) + ext;
        QString e;
        const bool seven = ext == QLatin1String(".7z");
        if (seven || !m_job.password.isEmpty()) {
            QStringList args { QStringLiteral("a"), QStringLiteral("-y"), QStringLiteral("-snl"), seven ? QStringLiteral("-t7z") : QStringLiteral("-tzip") };
            if (!m_job.password.isEmpty()) args << QStringLiteral("-p") << (seven ? QStringLiteral("-mhe=on") : QStringLiteral("-mem=AES256"));      // 7z ukrywa też nazwy
            e = tool(sevenZip(), args + QStringList { QStringLiteral("--"), tmp } + names, from, 0, m_job.password);
        } else if (ext == QLatin1String(".zip")) e = tool(QStringLiteral("zip"), QStringList { QStringLiteral("-r"), QStringLiteral("-y"), QStringLiteral("-q"), tmp } + names, from);
        else if (e = missing(ext); e.isEmpty()) e = tool(QStringLiteral("tar"), QStringList { QStringLiteral("--force-local"), QStringLiteral("--transform=s,^\\./,,"), QStringLiteral("-caf"), tmp } + names, from);
        if (!e.isEmpty()) {
            ::unlink(enc(tmp).constData());
            if (!stopped()) fail(target, e);
            return;
        }
        const int k = place(enc(tmp), target, false);
        if (k) fail(target, k == EEXIST ? tl("taka nazwa już tu jest") : why(k));
        else results << target;
    }

    // ---------- kosz ----------
    void trashAll()
    {
        m_title = tl("Przenoszenie do kosza");
        tick(QString(), true);
        for (const QString &raw : m_job.paths) {
            if (stopped()) return;
            const QString p = cleaned(raw);
            if (untouchable(p)) { fail(p, tl("tego katalogu nie można wyrzucić")); continue; }
            QString in;
            // Qt: kosz konta albo kosz danego dysku; bez kosza – błąd, plik zostaje
            if (QFile::moveToTrash(p, &in)) moved << Moved { in, p, true };
            else fail(p, tl("nie udało się przenieść do kosza"));
        }
    }

    static QString infoOf(const QString &trashed)
    {
        const QString files = dirOf(trashed);
        return nameOf(files) == QLatin1String("files") ? join(dirOf(files), QStringLiteral("info/") + nameOf(trashed) + QStringLiteral(".trashinfo")) : QString();
    }

    // wpis .trashinfo znika razem z elementem kosza
    static void forgetTrashed(const QString &path)
    {
        const QString info = infoOf(path);
        if (!info.isEmpty() && (path.contains(QLatin1String("/Trash/")) || path.contains(QLatin1String("/.Trash")))) ::unlink(enc(info).constData());
    }

    void restoreOne(const QString &trashed)
    {
        const QString info = infoOf(cleaned(trashed));
        QFile f(info);
        if (info.isEmpty() || !f.open(QIODevice::ReadOnly)) { fail(trashed, tl("nie wiadomo, skąd pochodzi")); return; }
        QString was;
        for (const QByteArray &l : f.readAll().split('\n'))
            if (l.startsWith("Path=")) { was = QFile::decodeName(QByteArray::fromPercentEncoding(l.mid(5).trimmed())); break; }
        f.close();
        if (was.isEmpty()) { fail(trashed, tl("nie wiadomo, skąd pochodzi")); return; }
        back({ cleaned(trashed), trashOrigin(dirOf(dirOf(info)), was), true });
    }

    // Element wraca na dawne miejsce; zajęte miejsce to błąd, nie zastąpienie
    void back(const Moved &m)
    {
        QDir().mkpath(dirOf(m.was));
        int e = renameNew(m.now, m.was);
        if (e == EXDEV && nameOf(m.now) == nameOf(m.was)) {                 // przeniesione między dyskami
            const int before = int(errors.size());
            m_filesAnswer = m_foldersAnswer = Skip;
            const QString r = transfer(m.now, dirOf(m.was), true, true);
            if (r.isEmpty() && errors.size() == before) fail(m.was, tl("na dawnym miejscu jest już coś o tej nazwie"));
            if (r.isEmpty()) return;
            e = 0;
        }
        if (e == EEXIST) fail(m.was, tl("na dawnym miejscu jest już coś o tej nazwie"));
        else if (e) fail(m.was, why(e));
        else {
            if (m.trashed) forgetTrashed(m.now);
            results << m.was;
        }
    }

    FileOps *q;
    const Job &m_job;
    QString m_title, m_detail;
    QElapsedTimer m_clock;
    qint64 m_total = 0, m_done = 0;
    int m_filesAnswer = -1, m_foldersAnswer = -1;
    static inline std::atomic_int m_temp { 0 };                  // wspólny: nazwy tymczasowe daje też wątek okna
    bool m_cleaning = false;
};

// ================= wątek główny =================

FileOps::FileOps(QObject *parent) : QObject(parent) { m_pool.setMaxThreadCount(1); }

FileOps::~FileOps()
{
    m_quit = true;
    m_answered.wakeAll();
    m_pool.clear();
    m_pool.waitForDone();
}

QString FileOps::trashDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash"); }

QStringList FileOps::diskTrashDirs()
{
    QFile f(qEnvironmentVariable("KAFEL_PLIKI_MOUNTINFO", QStringLiteral("/proc/self/mountinfo")));
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray uid = QByteArray::number(::getuid());
    const auto mine = [](const QByteArray &p, struct stat *st) { return ::lstat(p.constData(), st) == 0 && S_ISDIR(st->st_mode) && st->st_uid == ::getuid(); };
    QStringList out;
    QSet<std::pair<quint64, quint64>> seen;                     // ten sam dysk zamontowany w dwóch miejscach
    struct stat st {};
    if (::stat(enc(trashDir()).constData(), &st) == 0) seen.insert({ st.st_dev, st.st_ino });
    for (const QByteArray &line : f.readAll().split('\n')) {
        const qsizetype dash = line.indexOf(" - ");
        const QList<QByteArray> a = line.left(dash).split(' '), b = line.mid(dash + 3).split(' ');
        if (dash < 0 || a.size() < 6 || b.size() < 2 || !b[1].startsWith("/dev/")) continue;     // bez sieciowych: mogą nie odpowiadać
        QByteArray top;                                         // spacja w ścieżce to „\040”
        for (int i = 0; i < a[4].size(); ++i)
            if (a[4][i] == '\\' && i + 3 < a[4].size()) { top += char(a[4].mid(i + 1, 3).toInt(nullptr, 8)); i += 3; }
            else top += a[4][i];
        if (top == "/") top.clear();
        struct stat shared {};
        const bool sticky = ::lstat((top + "/.Trash").constData(), &shared) == 0 && S_ISDIR(shared.st_mode) && (shared.st_mode & S_ISVTX);
        for (const QByteArray &t : { top + "/.Trash-" + uid, sticky ? top + "/.Trash/" + uid : QByteArray() })
            if (!t.isEmpty() && mine(t, &st) && !seen.contains({ st.st_dev, st.st_ino })) {
                seen.insert({ st.st_dev, st.st_ino });
                out << QFile::decodeName(t);
            }
    }
    return out;
}

QString FileOps::trashOrigin(const QString &trashDir, const QString &recorded)
{
    if (recorded.startsWith(QLatin1Char('/'))) return cleaned(recorded);
    const QString up = dirOf(cleaned(trashDir));
    return cleaned(join(nameOf(up) == QLatin1String(".Trash") ? dirOf(up) : up, recorded));
}

QString FileOps::trashTopOf(const QString &path)
{
    const QString home = trashDir() + QStringLiteral("/files"), uid = QString::number(::getuid());
    if (path == home || path.startsWith(home + QLatin1Char('/'))) return home;
    for (const QString &t : { QStringLiteral("/.Trash-") + uid + QStringLiteral("/files"), QStringLiteral("/.Trash/") + uid + QStringLiteral("/files") }) {
        const qsizetype i = path.indexOf(t), end = i + t.size();
        if (i >= 0 && (path.size() == end || path.at(end) == QLatin1Char('/'))) return path.left(end);
    }
    return {};
}

void FileOps::start(Kind kind, const QStringList &paths, const QString &dir, const QList<Moved> &undo, const QString &password)
{
    if (paths.isEmpty() && kind != EmptyTrash && kind != Undo) return;
    ++m_jobs;
    emit progressChanged();
    m_pool.start([this, job = Job { ++m_lastJob, kind, paths, dir, undo, password }] {
        Worker w(this, job);
        if (job.id > m_cancelled && !m_quit) w.run();
        if (m_quit) return;
        QMetaObject::invokeMethod(this, [this, job, r = w.results, e = w.errors, m = w.moved] { done(job, r, e, m); }, Qt::QueuedConnection);
    });
}

void FileOps::done(const Job &job, const QStringList &results, const QStringList &errors, const QList<Moved> &moved)
{
    --m_jobs;
    if (m_jobs == 0) { m_title.clear(); m_detail.clear(); m_progress = -1; }
    if (job.kind == Trash) pushUndo(tl("Cofnij wyrzucenie"), moved);
    else if (job.kind == Move) pushUndo(tl("Cofnij przeniesienie"), moved);
    emit progressChanged();
    emit finished(job.kind, results, errors);
}

void FileOps::report(const QString &title, const QString &detail, double progress)
{
    if (m_jobs == 0) return;
    m_title = title;
    m_detail = detail;
    m_progress = progress;
    emit progressChanged();
}

void FileOps::pushUndo(const QString &text, const QList<Moved> &moved)
{
    if (moved.isEmpty()) return;
    m_undo.append({ text, moved });
    if (m_undo.size() > 30) m_undo.removeFirst();
    emit undoChanged();
}

void FileOps::undo()
{
    if (m_undo.isEmpty()) return;
    const UndoStep s = m_undo.takeLast();
    emit undoChanged();
    start(Undo, {}, {}, s.moved);
}

void FileOps::cancel()
{
    QMutexLocker lock(&m_mutex);
    m_cancelled = m_lastJob;
    m_answered.wakeAll();
}

void FileOps::answer(int a, bool forAll)
{
    QMutexLocker lock(&m_mutex);
    m_answer = a;
    m_forAll = forAll;
    m_answered.wakeAll();
}

void FileOps::givePassword(const QString &password)
{
    QMutexLocker lock(&m_mutex);
    m_password = password;
    m_given = true;
    m_answered.wakeAll();
}

void FileOps::drop(const QStringList &paths, const QString &dir, bool fromHere, bool forceCopy)
{
    QStringList same, other;
    struct stat to;
    if (::stat(enc(dir).constData(), &to) != 0) return;
    for (const QString &p : paths) {
        struct stat st;
        if (!stats(cleaned(p), &st)) continue;
        if (fromHere && !forceCopy && dirOf(cleaned(p)) == cleaned(dir)) continue;         // upuszczone tam, gdzie leży
        (fromHere && !forceCopy && st.st_dev == to.st_dev ? same : other) << p;
    }
    move(same, dir);
    copy(other, dir);
}

bool FileOps::isArchive(const QString &mime)
{
    static const QStringList known {
        QStringLiteral("application/zip"), QStringLiteral("application/x-tar"), QStringLiteral("application/x-compressed-tar"),
        QStringLiteral("application/x-bzip-compressed-tar"), QStringLiteral("application/x-bzip2-compressed-tar"), QStringLiteral("application/x-xz-compressed-tar"),
        QStringLiteral("application/x-zstd-compressed-tar"), QStringLiteral("application/x-lzma-compressed-tar"),
        QStringLiteral("application/x-7z-compressed"), QStringLiteral("application/vnd.rar"), QStringLiteral("application/x-rar") };
    return known.contains(mime);
}

QString FileOps::archiveError(const QString &name, const QString &password)
{
    if (const QString e = nameError(name); !e.isEmpty()) return e;
    const bool seven = !Worker::sevenZip().isEmpty(), is7z = name.endsWith(QLatin1String(".7z"), Qt::CaseInsensitive);
    if (is7z && name.size() > 3) return seven ? QString() : tl("Do .7z potrzebny jest program 7z.");
    if (!password.isEmpty()) {
        if (!name.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) return tl("Hasło można nadać tylko archiwom .zip i .7z.");
        if (!seven) return tl("Do archiwum z hasłem potrzebny jest program 7z.");
        if (std::any_of(password.cbegin(), password.cend(), [](QChar c) { return c.unicode() < 32 || c.unicode() > 126; }))
            return tl("Hasło do .zip nie może mieć polskich znaków. Użyj .7z albo innego hasła.");
    }
    for (const char *x : { ".zip", ".tar", ".tar.gz", ".tar.xz", ".tar.zst", ".tar.bz2" })
        if (name.endsWith(QLatin1String(x), Qt::CaseInsensitive) && name.size() > int(std::strlen(x))) return {};
    return tl("Zakończ nazwę na .zip, .7z, .tar.gz, .tar.xz albo .tar.zst.");
}

QString FileOps::nameError(const QString &name)
{
    if (name.trimmed().isEmpty()) return tl("Podaj nazwę.");
    if (name == QLatin1String(".") || name == QLatin1String("..")) return tl("Ta nazwa jest zarezerwowana.");
    if (name.contains(QLatin1Char('/')) || name.contains(QChar(0))) return tl("Nazwa nie może zawierać znaku „/”.");
    if (enc(name).size() > 255) return tl("Nazwa jest za długa.");
    return {};
}

QString FileOps::freeName(const QString &dir, const QString &name)
{
    // kropka na początku (ukryty) i katalogi typu „v1.2” nie są rozszerzeniem
    const bool folder = QFileInfo(join(dir, name)).isDir();
    int dot = folder ? -1 : int(name.lastIndexOf(QLatin1Char('.')));
    if (dot > 4 && name.left(dot).endsWith(QLatin1String(".tar"))) dot -= 4;
    if (dot <= 0) dot = int(name.size());
    for (int i = 2;; ++i) {
        const QString n = QStringLiteral("%1 (%2)%3").arg(name.left(dot)).arg(i).arg(name.mid(dot));
        if (!exists(join(dir, n))) return n;
    }
}

QString FileOps::freeArchive(const QString &dir, const QString &base)
{
    const QString n = base + QStringLiteral(".zip");
    return exists(join(dir, n)) ? freeName(dir, n) : n;
}

// „Plik” → „plik” na dysku nierozróżniającym wielkości liter: to ten sam plik
static bool sameFile(const QString &from, const QString &to)
{
    struct stat a, b;
    return nameOf(from).compare(nameOf(to), Qt::CaseInsensitive) == 0 && stats(from, &a) && stats(to, &b) && a.st_dev == b.st_dev && a.st_ino == b.st_ino && a.st_nlink == 1;
}

static int renameHere(const QString &from, const QString &to)
{
    const int e = renameNew(from, to);
    if (e != EEXIST || !sameFile(from, to)) return e;
    return ::rename(enc(from).constData(), enc(to).constData()) == 0 ? 0 : errno;
}

QVariantMap FileOps::plannedNames(const QStringList &paths, const QVariantMap &rule)
{
    const bool number = rule.value(QStringLiteral("mode")).toString() == QLatin1String("number");
    const QString find = rule.value(QStringLiteral("find")).toString(), with = rule.value(QStringLiteral("with")).toString(), base = rule.value(QStringLiteral("base")).toString();
    const int start = qMax(0, rule.value(QStringLiteral("start"), 1).toInt());
    QStringList names;
    for (int i = 0; i < paths.size(); ++i) {
        const QString was = nameOf(cleaned(paths.at(i)));
        int dot = QFileInfo(paths.at(i)).isDir() ? -1 : int(was.lastIndexOf(QLatin1Char('.')));
        if (dot > 4 && was.left(dot).endsWith(QLatin1String(".tar"))) dot -= 4;
        if (dot <= 0) dot = int(was.size());
        QString stem = was.left(dot);
        if (number) {                                           // „Wakacje ##” → „Wakacje 01”; bez # numer na końcu
            const qsizetype at = base.indexOf(QLatin1Char('#'));
            qsizetype n = 0;
            while (at >= 0 && at + n < base.size() && base.at(at + n) == QLatin1Char('#')) ++n;
            const QString digits = QString::number(start + i).rightJustified(at >= 0 ? n : QString::number(start + paths.size() - 1).size(), QLatin1Char('0'));
            stem = base.trimmed().isEmpty() ? digits : at >= 0 ? base.left(at) + digits + base.mid(at + n) : base + QLatin1Char(' ') + digits;
        } else if (!find.isEmpty()) stem.replace(find, with);
        names << (stem.isEmpty() ? QString() : stem + was.mid(dot));
    }
    QHash<QString, int> used;
    QSet<QString> sources;
    for (int i = 0; i < paths.size(); ++i) {
        ++used[join(dirOf(cleaned(paths.at(i))), names.at(i))];
        sources.insert(cleaned(paths.at(i)));
    }
    QVariantList items;
    int changed = 0, bad = 0;
    for (int i = 0; i < paths.size(); ++i) {
        const QString from = cleaned(paths.at(i)), to = join(dirOf(from), names.at(i));
        QString e = nameError(names.at(i));
        if (e.isEmpty() && used.value(to) > 1) e = tl("Kilka plików dostałoby tę samą nazwę.");
        else if (e.isEmpty() && to != from && !sources.contains(to) && exists(to) && !sameFile(from, to)) e = tl("„%1” już tu jest.").arg(names.at(i));
        else if (e.isEmpty() && untouchable(from)) e = tl("Tego katalogu nie można zmienić.");
        changed += to != from;
        bad += !e.isEmpty();
        items << QVariantMap { { QStringLiteral("path"), from }, { QStringLiteral("was"), nameOf(from) }, { QStringLiteral("name"), names.at(i) }, { QStringLiteral("error"), e } };
    }
    return { { QStringLiteral("items"), items }, { QStringLiteral("changed"), changed }, { QStringLiteral("bad"), bad } };
}

QString FileOps::renameMany(const QStringList &paths, const QStringList &names)
{
    if (paths.size() != names.size()) return tl("Podaj nazwę.");
    QList<QPair<QString, QString>> left;
    for (int i = 0; i < paths.size(); ++i) {
        const QString from = cleaned(paths.at(i));
        if (const QString e = nameError(names.at(i)); !e.isEmpty()) return e;
        if (untouchable(from)) return tl("Tego katalogu nie można zmienić.");
        if (nameOf(from) != names.at(i)) left.append({ from, join(dirOf(from), names.at(i)) });
    }
    QList<Moved> steps;
    QString error;
    // najpierw to, co ma wolne miejsce (1→2, 2→3: od końca); gdy zostanie samo koło (a↔b), jeden element idzie na chwilę obok
    while (!left.isEmpty() && error.isEmpty()) {
        bool any = false;
        for (qsizetype i = left.size() - 1; i >= 0 && error.isEmpty(); --i) {
            const auto [from, to] = left.at(i);
            if (exists(to) && !sameFile(from, to)) continue;
            if (const int e = renameHere(from, to)) { error = QStringLiteral("%1: %2").arg(nameOf(from), why(e)); break; }
            steps << Moved { to, from, false };
            left.removeAt(i);
            any = true;
        }
        if (any || !error.isEmpty() || left.isEmpty()) continue;
        const bool circle = std::any_of(left.cbegin(), left.cend(), [&](const auto &p) { return p.first == left.first().second; });
        const QString from = left.first().first, aside = QFile::decodeName(Worker::tempName(from));
        if (!circle) { error = tl("„%1” już tu jest.").arg(nameOf(left.first().second)); break; }
        if (const int e = renameNew(from, aside)) { error = QStringLiteral("%1: %2").arg(nameOf(from), why(e)); break; }
        steps << Moved { aside, from, false };
        left.first().first = aside;
    }
    if (!error.isEmpty()) {
        for (auto it = steps.crbegin(); it != steps.crend(); ++it) renameHere(it->now, it->was);
        return error;
    }
    pushUndo(tl("Cofnij zmianę nazw"), steps);
    return {};
}

QString FileOps::rename(const QString &path, const QString &name)
{
    if (const QString e = nameError(name); !e.isEmpty()) return e;
    const QString from = cleaned(path);
    if (untouchable(from)) return tl("Tego katalogu nie można zmienić.");
    if (nameOf(from) == name) return {};
    const QString to = join(dirOf(from), name);
    const int e = renameHere(from, to);
    if (e == EEXIST) return tl("„%1” już tu jest.").arg(name);
    if (e) return why(e);
    pushUndo(tl("Cofnij zmianę nazwy"), { { to, from, false } });
    return {};
}

QString FileOps::makeFolder(const QString &dir, const QString &name)
{
    if (const QString e = nameError(name); !e.isEmpty()) return e;
    if (::mkdir(enc(join(dir, name)).constData(), 0777) == 0) return {};
    return errno == EEXIST ? tl("„%1” już tu jest.").arg(name) : why(errno);
}

QString FileOps::makeFile(const QString &dir, const QString &name)
{
    if (const QString e = nameError(name); !e.isEmpty()) return e;
    const int fd = ::open(enc(join(dir, name)).constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
    if (fd < 0) return errno == EEXIST ? tl("„%1” już tu jest.").arg(name) : why(errno);
    ::close(fd);
    return {};
}
