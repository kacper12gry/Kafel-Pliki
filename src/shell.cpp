#include "shell.h"
#include "network.h"
#include <QStringDecoder>
#include <QMimeDatabase>
#include <QFile>
#include <algorithm>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "translator.h"

#include <QClipboard>
#include <QDateTime>
#include <QDirIterator>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QMimeData>
#include <QMimeDatabase>
#include <QUrl>

#include <cerrno>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

// ---------- schowek ----------

Shell::Shell(QObject *parent) : QObject(parent)
{
    m_pool.setMaxThreadCount(1);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &Shell::readClipboard);
    readClipboard();
}

Shell::~Shell()
{
    stopMeasuring();
    m_pool.waitForDone();
}

void Shell::readClipboard()
{
    m_clip.clear();
    m_cut = false;
    if (const QMimeData *d = QGuiApplication::clipboard()->mimeData(); d && d->hasUrls()) {
        m_clip = localPaths(d->urls());
        m_cut = d->data(QStringLiteral("application/x-kde-cutselection")) == "1"
             || d->data(QStringLiteral("x-special/gnome-copied-files")).startsWith("cut\n");
    }
    emit clipboardChanged();
}

void Shell::setClipboard(const QStringList &paths, bool cut)
{
    if (paths.isEmpty()) return;
    auto *d = new QMimeData;
    QList<QUrl> urls;
    QByteArray gnome = cut ? "cut" : "copy";
    for (const QString &p : paths) {
        urls << QUrl::fromLocalFile(p);
        gnome += '\n' + urls.last().toEncoded();
    }
    d->setUrls(urls);
    d->setText(paths.join(QLatin1Char('\n')));
    d->setData(QStringLiteral("x-special/gnome-copied-files"), gnome);
    d->setData(QStringLiteral("application/x-kde-cutselection"), cut ? "1" : "0");
    QGuiApplication::clipboard()->setMimeData(d);
    readClipboard();
}

QVariantMap Shell::takeClipboard()
{
    readClipboard();
    const QVariantMap r { { QStringLiteral("paths"), m_clip }, { QStringLiteral("cut"), m_cut } };
    if (m_cut) { QGuiApplication::clipboard()->clear(); readClipboard(); }
    return r;
}

void Shell::copyText(const QString &text) { QGuiApplication::clipboard()->setText(text); }

QString Shell::uriList(const QStringList &paths)
{
    QStringList l;
    for (const QString &p : paths) l << QString::fromLatin1(QUrl::fromLocalFile(p).toEncoded());
    return l.join(QStringLiteral("\r\n"));
}

QStringList Shell::localPaths(const QList<QUrl> &urls)
{
    QStringList l;
    for (const QUrl &u : urls) if (u.isLocalFile() && !u.toLocalFile().isEmpty()) l << u.toLocalFile();
    return l;
}

bool Shell::copyKeyHeld() { return QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier; }

// ---------- teksty i właściwości ----------

QString Shell::sizeText(qint64 b) { return b < 0 ? QString() : b < 1024 ? QString::number(b) + QStringLiteral(" B") : QLocale().formattedDataSize(b, 1, QLocale::DataSizeTraditionalFormat); }

QString Shell::timeText(const QDateTime &t)
{
    if (!t.isValid()) return {};
    const QLocale l;
    const qint64 days = t.date().daysTo(QDate::currentDate());
    const QString hour = l.toString(t.time(), QLocale::ShortFormat);
    if (days == 0) return tl("Dzisiaj, ") + hour;
    if (days == 1) return tl("Wczoraj, ") + hour;
    return l.toString(t.date(), QStringLiteral("d MMM yyyy")) + QStringLiteral(", ") + hour;
}

QVariantMap Shell::sample(const QString &path)
{
    const QVariantMap none { { QStringLiteral("ok"), false } };
    if (Network::remote(path)) return none;                         // odczyt z serwera zatrzymałby okno
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);      // potok nie zawiesi programu
    if (fd < 0) return none;
    struct stat st;
    QByteArray b;
    if (::fstat(fd, &st) == 0 && S_ISREG(st.st_mode)) {
        b.resize(64 << 10);
        const ssize_t n = ::read(fd, b.data(), size_t(b.size()));
        b.truncate(n > 0 ? n : 0);
    }
    ::close(fd);
    if (b.isEmpty() || b.contains('\0')) return none;
    const bool cut = st.st_size > b.size();
    if (cut) for (int i = 0; i < 3 && !b.isEmpty() && (uchar(b.back()) & 0x80); ++i) b.chop(1);         // znak przecięty w połowie
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8(b);
    if (utf8.hasError()) {                                          // stare kodowanie albo jednak nie tekst
        const auto odd = std::count_if(b.cbegin(), b.cend(), [](char c) { return uchar(c) < 32 && c != '\n' && c != '\r' && c != '\t' && c != '\f' && c != 27; });
        if (odd * 50 > b.size() || !QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).inherits(QStringLiteral("text/plain"))) return none;
        text = QString::fromLatin1(b);
    }
    return { { QStringLiteral("ok"), true }, { QStringLiteral("text"), text }, { QStringLiteral("cut"), cut } };
}

QVariantMap Shell::details(const QString &path)
{
    const QFileInfo i(path);
    const QMimeType t = QMimeDatabase().mimeTypeForFile(path);
    struct stat st {};
    ::lstat(QFile::encodeName(path).constData(), &st);
    QString rights;
    for (int k = 8; k >= 0; --k) rights += st.st_mode & (1u << k) ? QLatin1Char("xwr"[k % 3]) : QLatin1Char('-');
    return { { QStringLiteral("name"), i.fileName() }, { QStringLiteral("dir"), i.path() }, { QStringLiteral("isDir"), i.isDir() },
             { QStringLiteral("mime"), t.name() }, { QStringLiteral("type"), i.isDir() ? tl("Katalog") : t.comment() },
             { QStringLiteral("target"), i.isSymLink() ? i.readSymLink() : QString() }, { QStringLiteral("modified"), i.lastModified() },
             { QStringLiteral("owner"), i.owner() + QStringLiteral(" / ") + i.group() }, { QStringLiteral("rights"), rights },
             { QStringLiteral("mode"), int(st.st_mode & 0777) }, { QStringLiteral("mine"), st.st_uid == ::geteuid() && !i.isSymLink() } };
}

static QString changeMode(const QString &path, mode_t clear, mode_t set)
{
    const QByteArray p = QFile::encodeName(path);
    struct stat st {};
    if (::lstat(p.constData(), &st) != 0) return QString::fromLocal8Bit(std::strerror(errno));
    if (S_ISLNK(st.st_mode)) return tl("To dowiązanie.");
    return ::chmod(p.constData(), (st.st_mode & 07777 & ~clear) | set) == 0 ? QString() : QString::fromLocal8Bit(std::strerror(errno));
}

QString Shell::setAccess(const QString &path, int who, int level)
{
    if (who < 0 || who > 2) return {};
    const bool dir = QFileInfo(path).isDir();
    mode_t bits = level == 2 ? 6 : level == 1 ? 4 : 0;
    if (dir && bits) bits |= 1;
    // z odebranym odczytem pliku znika też jego uruchamianie
    const mode_t clear = dir || !bits ? 7 : 6;
    return changeMode(path, clear << (6 - 3 * who), bits << (6 - 3 * who));
}

QString Shell::setExecutable(const QString &path, bool on)
{
    const int mode = details(path).value(QStringLiteral("mode")).toInt();
    return changeMode(path, 0111, on ? mode_t((mode & 0444) >> 2) | 0100 : 0);       // tylko ci, którzy mogą czytać
}

void Shell::stopMeasuring() { if (m_stop) *m_stop = true; }

void Shell::measure(const QStringList &paths)
{
    stopMeasuring();
    m_stop = std::make_shared<std::atomic_bool>(false);
    m_measured = QStringLiteral("obliczanie…");
    emit measuredChanged();
    m_pool.start([this, paths, stop = m_stop] {
        qint64 size = 0;
        int files = 0, dirs = 0;
        for (const QString &p : paths) {
            const QFileInfo i(p);
            if (!i.isDir() || i.isSymLink()) { size += i.isSymLink() ? 0 : i.size(); ++files; continue; }
            QDirIterator it(p, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                if (*stop) return;
                it.next();
                const QFileInfo f = it.fileInfo();
                if (f.isSymLink()) ++files;
                else if (f.isDir()) ++dirs;
                else { ++files; size += f.size(); }
            }
        }
        QString text = sizeText(size);
        if (files + dirs > 1 || dirs) text += QStringLiteral(" (") + tl("%n plik", files)
            + (dirs ? QStringLiteral(", ") + tl("%n katalog", dirs) : QString()) + QLatin1Char(')');
        QMetaObject::invokeMethod(this, [this, text, stop] { if (*stop) return; m_measured = text; emit measuredChanged(); }, Qt::QueuedConnection);
    });
}
