#include "foldermodel.h"
#include "translator.h"
#include "fileops.h"
#include "fileicons.h"          // Kafel-Ui
#include "folderlook.h"
#include "network.h"

#include <QDir>
#include <QFile>
#include <QLocale>
#include <QMimeDatabase>
#include <QStandardPaths>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace {

QString trashFiles() { return FileOps::trashDir() + QStringLiteral("/files"); }

const QHash<QString, QString> &folderIcons()
{
    static const QHash<QString, QString> icons = [] {
        QHash<QString, QString> h;
        using P = QStandardPaths;
        for (const auto &[where, icon] : { std::pair { P::DesktopLocation, "user-desktop" }, { P::DocumentsLocation, "folder-documents" },
                                           { P::DownloadLocation, "folder-download" }, { P::MusicLocation, "folder-music" },
                                           { P::PicturesLocation, "folder-pictures" }, { P::MoviesLocation, "folder-videos" } })
            h.insert(P::writableLocation(where), QLatin1String(icon) + QStringLiteral(",folder"));
        h.insert(QDir::homePath(), QStringLiteral("user-home,folder"));
        return h;
    }();
    return icons;
}

// symbol na folderze o znanym przeznaczeniu
const QHash<QString, QString> &folderSymbols()
{
    static const QHash<QString, QString> symbols = [] {
        QHash<QString, QString> h;
        using P = QStandardPaths;
        for (const auto &[where, symbol] : { std::pair { P::DesktopLocation, "display" }, { P::DocumentsLocation, "document" }, { P::DownloadLocation, "download" },
                                             { P::MusicLocation, "music" }, { P::PicturesLocation, "photo" }, { P::MoviesLocation, "film" } })
            h.insert(P::writableLocation(where), QLatin1String(symbol));
        h.insert(QDir::homePath(), QStringLiteral("home"));
        return h;
    }();
    return symbols;
}

Entry entryFor(int fd, const char *raw, const QString &dir, const QMimeDatabase &db)
{
    Entry e;
    e.name = QFile::decodeName(raw);
    e.path = dir.endsWith(QLatin1Char('/')) ? dir + e.name : dir + QLatin1Char('/') + e.name;
    e.hidden = raw[0] == '.';
    struct stat st {};
    if (::fstatat(fd, raw, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISLNK(st.st_mode)) {
        e.link = true;
        struct stat to {};
        if (::fstatat(fd, raw, &to, 0) == 0) st = to;
        else e.broken = true;
    }
    e.dir = S_ISDIR(st.st_mode);
    e.size = e.dir ? 0 : st.st_size;
    e.time = st.st_mtime;
    if (e.dir) {
        e.mime = QStringLiteral("inode/directory");
        e.type = tl("Katalog");
        e.icon = folderIcons().value(e.path, QStringLiteral("folder"));
        const QStringList own = FolderLook::parts(e.path);      // sam kolor nie zabiera symbolu, np. nuty z Muzyki
        e.look = QStringLiteral("folder/%1/%2").arg(own[0].isEmpty() ? folderSymbols().value(e.path) : own[0], own[1]);
    } else {
        // po nazwie, bez czytania treści – szybko także na dysku sieciowym; dokładnie dopiero przy otwieraniu
        const QMimeType t = db.mimeTypeForFile(e.name, QMimeDatabase::MatchExtension);
        const bool program = t.isDefault() && S_ISREG(st.st_mode) && (st.st_mode & 0111);
        e.mime = t.name();
        e.type = e.broken ? tl("Dowiązanie donikąd") : program ? tl("Program")
               : t.isDefault() ? tl("Plik") : t.comment();
        e.icon = program ? QStringLiteral("application-x-executable")
                         : t.iconName() + QLatin1Char(',') + t.genericIconName() + QStringLiteral(",text-x-generic,unknown");
        QString suffix = QFileInfo(e.name).suffix();            // tylko krótkie i proste: „tar.gz” → GZ, „v1.2 kopia” → nic
        if (suffix.size() > 4 || e.name.lastIndexOf(QLatin1Char('.')) <= 0
            || !std::all_of(suffix.cbegin(), suffix.cend(), [](QChar c) { return c.unicode() < 128 && c.isLetterOrNumber(); })) suffix.clear();
        e.look = QStringLiteral("file/%1/%2").arg(program ? QStringLiteral("program") : FileIcons::kindOf(e.mime), suffix.toLower());
    }
    return e;
}

} // namespace

FolderModel::FolderModel(QObject *parent) : QAbstractListModel(parent)
{
    if (QLocale().language() == QLocale::C) m_collator.setLocale(QLocale(QLocale::Polish));    // „C” nie umie liczb ani „ż”
    m_collator.setNumericMode(true);                    // „plik 2” przed „plik 10”
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    m_pool.setMaxThreadCount(4);                        // zawieszony dysk sieciowy nie blokuje następnego katalogu
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(150);
    connect(&m_refresh, &QTimer::timeout, this, [this] { start(false); });

    m_inotify = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_inotify >= 0) {
        m_notifier = new QSocketNotifier(m_inotify, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, [this] {
            alignas(inotify_event) char buf[16384];
            bool any = false;
            ssize_t n;
            while ((n = ::read(m_inotify, buf, sizeof buf)) > 0)
                for (char *p = buf; p < buf + n;) {
                    const auto *ev = reinterpret_cast<const inotify_event *>(p);
                    if (m_watches.contains(ev->wd)) any = true;
                    p += sizeof(inotify_event) + ev->len;
                }
            // nie przesuwany przy każdym zdarzeniu – lista rośnie też w trakcie długiego kopiowania
            if (any && m_search.isEmpty() && !m_refresh.isActive()) m_refresh.start();
        });
    }
}

FolderModel::~FolderModel()
{
    if (m_stop) *m_stop = true;
    m_pool.clear();
    m_pool.waitForDone(2000);
    delete m_notifier;
    if (m_inotify >= 0) ::close(m_inotify);
}

QHash<int, QByteArray> FolderModel::roleNames() const
{
    return { { NameRole, "name" }, { PathRole, "path" }, { DirRole, "isDir" }, { LinkRole, "isLink" }, { BrokenRole, "broken" },
             { HiddenRole, "isHidden" }, { SizeRole, "size" }, { TimeRole, "time" }, { TypeRole, "type" }, { MimeRole, "mime" },
             { IconRole, "icon" }, { LookRole, "look" }, { ThumbRole, "thumb" }, { OriginRole, "origin" }, { SelectedRole, "isSelected" } };
}

QVariant FolderModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const Entry &e = m_rows.at(index.row());
    switch (role) {
    case NameRole: return e.name;
    case PathRole: return e.path;
    case DirRole: return e.dir;
    case LinkRole: return e.link;
    case BrokenRole: return e.broken;
    case HiddenRole: return e.hidden;
    case SizeRole: return e.size;
    case TimeRole: return QDateTime::fromSecsSinceEpoch(e.time);
    case TypeRole: return e.type;
    case MimeRole: return e.mime;
    case IconRole: return e.icon;
    case LookRole: return e.look;
    case ThumbRole:                                     // hex: nazwa z „%”, „#”, „?” nie przejdzie przez adres bez zmian
    {
        const char *kind = e.mime.startsWith(QLatin1String("image/")) && e.size <= (64 << 20) ? "image"
                         : e.mime.startsWith(QLatin1String("video/")) ? "video" : e.mime == QLatin1String("application/pdf") ? "pdf" : nullptr;
        // z sieci miniatura to pobranie całego pliku: tylko małe obrazy. Telefon ma własne, gotowe (ThumbProvider::fromPhone).
        if (kind && Network::phone(e.path)) kind = *kind == 'p' ? nullptr : kind;
        else if (kind && Network::remote(e.path) && (*kind != 'i' || e.size > (4 << 20))) kind = nullptr;
        return e.dir || !kind || e.size == 0 ? QString()
             : QStringLiteral("image://thumb/%1/%2/%3").arg(QString::fromLatin1(e.path.toUtf8().toHex())).arg(e.time).arg(QLatin1String(kind));
    }
    case OriginRole: return e.origin;
    case SelectedRole: return m_selected.contains(e.path);
    }
    return {};
}

QString FolderModel::symbolOf(const QString &dir) { return folderSymbols().value(dir); }
bool FolderModel::trashTop() const { return m_path == trashFiles(); }
bool FolderModel::trash() const { return !FileOps::trashTopOf(m_path).isEmpty(); }

void FolderModel::setPath(const QString &p)
{
    const QString path = QDir::cleanPath(p);
    if (path == m_path || (!path.isEmpty() && !path.startsWith(QLatin1Char('/')))) return;
    m_path = path;
    if (path.isEmpty()) {                                       // schowany panel: koniec czytania i obserwowania
        if (m_stop) *m_stop = true;
        m_refresh.stop();
        for (const int w : std::exchange(m_watches, {})) ::inotify_rm_watch(m_inotify, w);
        m_loading = m_fresh = m_again = m_writable = false;
        m_free = -1;
        m_filter.clear(); m_search.clear(); m_later.clear(); m_error.clear();
        m_all.clear();
        apply(true);
        emit pathChanged();
        emit viewChanged();
        emit stateChanged();
        return;
    }
    if (trashTop()) QDir().mkpath(path);
    m_filter.clear();
    m_search.clear();
    m_later.clear();
    emit pathChanged();
    emit viewChanged();
    start(true);
}

void FolderModel::refresh() { start(false); }

void FolderModel::startSearch(const QString &text)
{
    const QString t = text.trimmed();
    if (t == m_search) return;
    m_search = t;
    m_filter.clear();
    emit viewChanged();
    start(true);
}

void FolderModel::start(bool fresh)
{
    if (m_path.isEmpty()) return;
    if (!fresh && m_loading) { m_again = true; return; }        // odczyt już trwa – powtórzy się po nim
    if (m_stop) *m_stop = true;
    m_stop = std::make_shared<std::atomic_bool>(false);
    m_again = false;
    m_loading = true;
    if (fresh) {
        m_fresh = true;
        m_refresh.stop();
        m_error.clear();
        m_all.clear();
        apply(true);
    }
    if (fresh || trashTop()) watch();                           // przed odczytem – zmiana w trakcie nie umknie; kosze przybywają z dyskami
    emit stateChanged();
    m_pool.start([this, path = m_path, search = m_search, stop = m_stop] {
        const Scan s = scan(path, search, stop);
        if (*stop) return;
        QMetaObject::invokeMethod(this, [this, s, stop] {
            if (*stop) return;                                  // w międzyczasie inny katalog
            m_loading = false;
            m_all = s.entries;
            m_error = s.error;
            m_writable = s.writable;
            m_free = s.free;
            const bool first = std::exchange(m_fresh, false);
            apply(first);
            emit stateChanged();
            if (first) emit loaded();
            if (s.missing) emit gone();
            if (m_again) m_refresh.start();
        }, Qt::QueuedConnection);
    });
}

FolderModel::Scan FolderModel::scan(const QString &path, const QString &search, const Token &stop)
{
    Scan out;
    const QMimeDatabase db;
    const bool trash = path == trashFiles();
    QStringList todo { path };
    if (trash) for (const QString &t : FileOps::diskTrashDirs()) todo << t + QStringLiteral("/files");
    while (!todo.isEmpty()) {
        const QString dir = todo.takeFirst();
        const int fd = ::open(QFile::encodeName(dir).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        DIR *d = fd >= 0 ? ::fdopendir(fd) : nullptr;
        if (!d) {
            if (dir != path) continue;                          // szukanie: katalog bez dostępu pomijamy
            const int e = errno;
            if (fd >= 0) ::close(fd);
            out.missing = e == ENOENT || e == ENOTDIR;
            out.error = e == EACCES ? tl("Nie masz uprawnień do tego katalogu.")
                      : out.missing ? tl("Tego katalogu już nie ma.") : QString::fromLocal8Bit(std::strerror(e));
            return out;
        }
        while (dirent *e = ::readdir(d)) {
            if (*stop) { ::closedir(d); return out; }
            if (!std::strcmp(e->d_name, ".") || !std::strcmp(e->d_name, "..")) continue;
            if (!search.isEmpty()) {
                if (e->d_name[0] == '.') continue;              // szukanie nie zagląda do ukrytych
                const bool match = QFile::decodeName(e->d_name).contains(search, Qt::CaseInsensitive);
                Entry en;
                if (match || e->d_type == DT_DIR || e->d_type == DT_UNKNOWN) en = entryFor(fd, e->d_name, dir, db);
                if (match) {
                    en.origin = dir == path ? QString() : dir.mid(path.endsWith(QLatin1Char('/')) ? path.size() : path.size() + 1);
                    out.entries << en;
                }
                if (en.dir && !en.link) todo << en.path;
                if (out.entries.size() >= SearchLimit) { todo.clear(); break; }
                continue;
            }
            Entry en = entryFor(fd, e->d_name, dir, db);
            if (trash) {
                const QString bin = dir.section(QLatin1Char('/'), 0, -2);
                QFile info(bin + QStringLiteral("/info/") + en.name + QStringLiteral(".trashinfo"));
                if (info.open(QIODevice::ReadOnly))
                    for (const QByteArray &l : info.read(16384).split('\n'))
                        if (l.startsWith("Path=")) {
                            const QString was = FileOps::trashOrigin(bin, QFile::decodeName(QByteArray::fromPercentEncoding(l.mid(5).trimmed())));
                            en.origin = was.section(QLatin1Char('/'), 0, -2);
                            if (const QString n = was.section(QLatin1Char('/'), -1); !n.isEmpty()) en.name = n;
                        }
                en.hidden = false;
            }
            out.entries << en;
        }
        ::closedir(d);
    }
    const QByteArray p = QFile::encodeName(path);
    out.writable = ::access(p.constData(), W_OK | X_OK) == 0;
    struct statvfs vfs;
    if (::statvfs(p.constData(), &vfs) == 0 && vfs.f_blocks > 0) out.free = qint64(vfs.f_bavail) * qint64(vfs.f_frsize);
    return out;
}

void FolderModel::watch()
{
    if (m_inotify < 0) return;
    for (const int w : std::exchange(m_watches, {})) ::inotify_rm_watch(m_inotify, w);
    if (!m_search.isEmpty()) return;
    QStringList dirs { m_path };
    if (trashTop()) for (const QString &t : FileOps::diskTrashDirs()) dirs << t + QStringLiteral("/files");
    for (const QString &d : std::as_const(dirs))
        if (const int w = ::inotify_add_watch(m_inotify, QFile::encodeName(d).constData(),
                IN_CREATE | IN_DELETE | IN_MOVE | IN_ATTRIB | IN_CLOSE_WRITE | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR); w >= 0) m_watches << w;
}

bool FolderModel::less(const Entry &a, const Entry &b) const
{
    if (a.dir != b.dir) return a.dir;                           // katalogi zawsze pierwsze
    int c = 0;
    if (m_sortKey == QLatin1String("size")) c = a.size < b.size ? -1 : a.size > b.size;
    else if (m_sortKey == QLatin1String("time")) c = a.time < b.time ? -1 : a.time > b.time;
    else if (m_sortKey == QLatin1String("type")) c = m_collator.compare(a.type, b.type);
    if (c) return m_descending ? c > 0 : c < 0;
    // bez rozszerzenia: „Plik.txt” przed „Plik (2).txt”
    const auto stem = [](const Entry &e) { const qsizetype dot = e.dir ? -1 : e.name.lastIndexOf(QLatin1Char('.')); return QStringView(e.name).left(dot > 0 ? dot : e.name.size()); };
    c = m_collator.compare(stem(a), stem(b));
    if (!c) c = m_collator.compare(a.name, b.name);
    if (c) return m_descending && m_sortKey == QLatin1String("name") ? c > 0 : c < 0;
    return a.path < b.path;
}

void FolderModel::apply(bool reset)
{
    QList<Entry> next;
    for (const Entry &e : std::as_const(m_all))
        if ((m_showHidden || !e.hidden) && (m_filter.isEmpty() || e.name.contains(m_filter, Qt::CaseInsensitive)) && accepts(e)) next << e;
    std::sort(next.begin(), next.end(), [this](const Entry &a, const Entry &b) { return less(a, b); });

    // drobna zmiana: tylko różnice, żeby lista nie skakała; duża albo inna kolejność – od nowa
    if (!reset) {
        QHash<QString, int> at;
        for (int i = 0; i < next.size(); ++i) at.insert(next.at(i).path, i);
        int kept = 0, last = -1;
        for (const Entry &e : std::as_const(m_rows)) {
            const int i = at.value(e.path, -1);
            if (i < 0) continue;
            if (i < last) { reset = true; break; }
            last = i;
            ++kept;
        }
        if (m_rows.size() - kept + next.size() - kept > 300) reset = true;
        if (!reset) {
            for (int i = int(m_rows.size()) - 1; i >= 0; --i)
                if (!at.contains(m_rows.at(i).path)) {
                    beginRemoveRows({}, i, i);
                    m_rows.removeAt(i);
                    endRemoveRows();
                }
            for (int i = 0; i < next.size(); ++i) {
                if (i >= m_rows.size() || m_rows.at(i).path != next.at(i).path) {
                    beginInsertRows({}, i, i);
                    m_rows.insert(i, next.at(i));
                    endInsertRows();
                } else if (!(m_rows.at(i) == next.at(i))) {
                    m_rows[i] = next.at(i);
                    emit dataChanged(index(i), index(i));
                }
            }
        }
    }
    if (reset) {
        beginResetModel();
        m_rows = next;
        endResetModel();
    }

    QSet<QString> visible, now, arrived;
    for (const Entry &e : std::as_const(m_rows)) visible.insert(e.path);
    for (const QString &p : std::as_const(m_later)) if (visible.contains(p)) arrived.insert(p);
    if (!arrived.isEmpty()) {
        now = arrived;
        m_later -= arrived;
    } else for (const QString &p : std::as_const(m_selected)) if (visible.contains(p)) now.insert(p);
    setSelection(now);
    if (!arrived.isEmpty())
        for (int i = 0; i < m_rows.size(); ++i)
            if (arrived.contains(m_rows.at(i).path)) { emit revealed(i); break; }
    emit stateChanged();
}

bool FolderModel::accepts(const Entry &e) const
{
    if (e.dir) return true;
    if (m_dirsOnly) return false;
    if (m_globs.isEmpty() && m_mimes.isEmpty()) return true;
    for (const QRegularExpression &g : m_globs) if (g.match(e.name).hasMatch()) return true;
    if (m_mimes.isEmpty()) return false;
    const QMimeType t = QMimeDatabase().mimeTypeForName(e.mime);
    for (const QString &m : m_mimes)
        if (m.endsWith(QLatin1Char('*')) ? e.mime.startsWith(QStringView(m).chopped(1)) : e.mime == m || (t.isValid() && t.inherits(m))) return true;
    return false;
}

void FolderModel::setAccept(bool dirsOnly, const QStringList &globs, const QStringList &mimes)
{
    m_dirsOnly = dirsOnly;
    m_mimes = mimes;
    m_globs.clear();
    for (const QString &g : globs) m_globs << QRegularExpression(QRegularExpression::wildcardToRegularExpression(g), QRegularExpression::CaseInsensitiveOption);
    apply(false);
}

void FolderModel::setFilter(const QString &f)
{
    if (f == m_filter) return;
    m_filter = f;
    emit viewChanged();
    apply(false);
}

void FolderModel::setShowHidden(bool on)
{
    if (on == m_showHidden) return;
    m_showHidden = on;
    emit viewChanged();
    apply(false);
}

void FolderModel::sortBy(const QString &key, bool descending)
{
    if (key == m_sortKey && descending == m_descending) return;
    m_sortKey = key;
    m_descending = descending;
    emit viewChanged();
    apply(true);
}

QVariantMap FolderModel::get(int row) const
{
    QVariantMap m;
    if (row < 0 || row >= m_rows.size()) return m;
    const auto roles = roleNames();
    for (auto it = roles.begin(); it != roles.end(); ++it) m.insert(QString::fromLatin1(it.value()), data(index(row), it.key()));
    return m;
}

int FolderModel::indexOf(const QString &path) const
{
    for (int i = 0; i < m_rows.size(); ++i) if (m_rows.at(i).path == path) return i;
    return -1;
}

int FolderModel::find(const QString &prefix, int from) const
{
    const int n = int(m_rows.size());
    for (int k = 0; k < n; ++k) {
        const int i = (qMax(0, from) + k) % n;
        if (m_rows.at(i).name.startsWith(prefix, Qt::CaseInsensitive)) return i;
    }
    return -1;
}

// ---------- zaznaczenie ----------

QStringList FolderModel::selected() const
{
    QStringList l;
    if (!m_selected.isEmpty())
        for (const Entry &e : m_rows) if (m_selected.contains(e.path)) l << e.path;
    return l;
}

qint64 FolderModel::selectedSize() const
{
    qint64 s = 0;
    if (!m_selected.isEmpty())
        for (const Entry &e : m_rows) if (m_selected.contains(e.path)) s += e.size;
    return s;
}

void FolderModel::setSelection(const QSet<QString> &now)
{
    if (now == m_selected) return;
    const QSet<QString> old = std::exchange(m_selected, now);
    for (int i = 0; i < m_rows.size(); ++i)
        if (const QString &p = m_rows.at(i).path; old.contains(p) != now.contains(p)) emit dataChanged(index(i), index(i), { SelectedRole });
    emit selectionChanged();
}

bool FolderModel::isSelected(int row) const { return row >= 0 && row < m_rows.size() && m_selected.contains(m_rows.at(row).path); }
void FolderModel::select(int row) { if (row >= 0 && row < m_rows.size()) setSelection({ m_rows.at(row).path }); }
void FolderModel::clearSelection() { setSelection({}); }

void FolderModel::toggle(int row)
{
    if (row < 0 || row >= m_rows.size()) return;
    QSet<QString> s = m_selected;
    const QString p = m_rows.at(row).path;
    if (!s.remove(p)) s.insert(p);
    setSelection(s);
}

void FolderModel::selectRange(int from, int to, bool add)
{
    QSet<QString> s = add ? m_selected : QSet<QString>();
    for (int i = qMax(0, qMin(from, to)); i <= qMax(from, to) && i < m_rows.size(); ++i) s.insert(m_rows.at(i).path);
    setSelection(s);
}

void FolderModel::selectBand(int col0, int row0, int col1, int row1, int columns, bool add)
{
    QSet<QString> s = add ? m_kept : QSet<QString>();
    for (int r = qMax(0, row0); r <= row1 && r * columns < m_rows.size(); ++r)
        for (int c = qMax(0, col0); c <= qMin(col1, columns - 1); ++c)
            if (const int i = r * columns + c; i < m_rows.size()) s.insert(m_rows.at(i).path);
    setSelection(s);
}

void FolderModel::selectAll()
{
    QSet<QString> s;
    for (const Entry &e : std::as_const(m_rows)) s.insert(e.path);
    setSelection(s);
}

void FolderModel::selectLater(const QStringList &paths)
{
    m_later = QSet<QString>(paths.begin(), paths.end());
    if (!m_loading) apply(false);
}
