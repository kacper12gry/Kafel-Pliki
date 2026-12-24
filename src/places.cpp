#include "places.h"
#include "translator.h"
#include "fileops.h"

#include <QDir>
#include <QFileInfo>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QUrl>

#include <fcntl.h>
#include <unistd.h>

static QVariantMap item(const QString &path, const QString &label, const char *icon, const char *kind)
{
    return { { QStringLiteral("path"), path }, { QStringLiteral("label"), label },
             { QStringLiteral("icon"), QLatin1String(icon) }, { QStringLiteral("kind"), QLatin1String(kind) } };
}

QString Places::home() { return QDir::homePath(); }
QString Places::trash() { return FileOps::trashDir() + QStringLiteral("/files"); }

Places::Places(QObject *parent) : QObject(parent)
{
    m_mounts = ::open("/proc/self/mountinfo", O_RDONLY | O_CLOEXEC);
    if (m_mounts >= 0) {                        // jądro zgłasza zmianę montowań jako „exception”
        auto *n = new QSocketNotifier(m_mounts, QSocketNotifier::Exception, this);
        connect(n, &QSocketNotifier::activated, this, &Places::rebuild);
    }
    rebuild();
}

Places::~Places() { if (m_mounts >= 0) ::close(m_mounts); }

QVariantList Places::disks(const QByteArray &mountinfo)
{
    QVariantList out;
    for (const QByteArray &line : mountinfo.split('\n')) {
        const QList<QByteArray> f = line.split(' ');
        if (f.size() < 7) continue;
        QByteArray raw;                         // spacja w ścieżce to „\040”
        for (int i = 0; i < f[4].size(); ++i)
            if (f[4][i] == '\\' && i + 3 < f[4].size()) { raw += char(f[4].mid(i + 1, 3).toInt(nullptr, 8)); i += 3; }
            else raw += f[4][i];
        const QString p = QFile::decodeName(raw);
        const bool media = p.startsWith(QLatin1String("/run/media/")) || p.startsWith(QLatin1String("/media/"));
        if (!media && !p.startsWith(QLatin1String("/mnt/")) && p != QLatin1String("/mnt")) continue;
        out << item(p, p.section(QLatin1Char('/'), -1), media ? "usb" : "disk", "disk");
    }
    return out;
}

void Places::rebuild()
{
    QByteArray info;
    if (m_mounts >= 0) {
        ::lseek(m_mounts, 0, SEEK_SET);
        char buf[8192];
        for (ssize_t n; (n = ::read(m_mounts, buf, sizeof buf)) > 0;) info.append(buf, n);
    }
    QVariantList l { item(home(), tl("Katalog domowy"), "home", "folder") };
    using P = QStandardPaths;
    for (const auto &[where, icon] : { std::pair { P::DesktopLocation, "display" }, { P::DownloadLocation, "download" }, { P::DocumentsLocation, "document" },
                                       { P::PicturesLocation, "photo" }, { P::MusicLocation, "music" }, { P::MoviesLocation, "film" } })
        if (const QString d = QDir::cleanPath(P::writableLocation(where)); d != home() && QFileInfo(d).isDir())
            l << item(d, d.section(QLatin1Char('/'), -1), icon, "folder");
    for (const QString &b : m_settings.value(QStringLiteral("bookmarks")).toStringList())
        l << item(b, b == QLatin1String("/") ? b : b.section(QLatin1Char('/'), -1), "folder", "bookmark");
    l << item(trash(), tl("Kosz"), "trash", "trash") << item(QStringLiteral("/"), tl("System plików"), "storage", "disk");
    l << disks(info);
    if (l == m_items) return;
    m_items = l;
    emit changed();
}

void Places::addBookmark(const QString &path)
{
    QStringList b = m_settings.value(QStringLiteral("bookmarks")).toStringList();
    for (const QVariant &i : std::as_const(m_items)) if (i.toMap().value(QStringLiteral("path")) == path) return;
    m_settings.setValue(QStringLiteral("bookmarks"), b << path);
    rebuild();
}

void Places::removeBookmark(const QString &path)
{
    QStringList b = m_settings.value(QStringLiteral("bookmarks")).toStringList();
    b.removeAll(path);
    m_settings.setValue(QStringLiteral("bookmarks"), b);
    rebuild();
}

QString Places::parentOf(const QString &path)
{
    const QString up = path.left(path.lastIndexOf(QLatin1Char('/')));
    return up.isEmpty() ? QStringLiteral("/") : FileOps::trashTopOf(up) == up ? trash() : up;
}

QVariantList Places::crumbs(const QString &path) const
{
    QString root = QStringLiteral("/"), label = QStringLiteral("/");
    for (const QVariant &v : m_items) {
        const QVariantMap m = v.toMap();
        const QString kind = m.value(QStringLiteral("kind")).toString(), p = m.value(QStringLiteral("path")).toString();
        const bool start = p == home() || kind == QLatin1String("trash") || (kind == QLatin1String("disk") && p != QLatin1String("/"));
        if (start && (path == p || path.startsWith(p + QLatin1Char('/'))) && p.size() > root.size()) {
            root = p;
            label = m.value(QStringLiteral("label")).toString();
        }
    }
    for (auto it = network.cbegin(); it != network.cend(); ++it)
        if ((path == it.key() || path.startsWith(it.key() + QLatin1Char('/'))) && it.key().size() > root.size()) {
            root = it.key();
            label = it.value();
        }
    QVariantList out { QVariantMap { { QStringLiteral("label"), label }, { QStringLiteral("path"), root } } };
    if (const QString t = FileOps::trashTopOf(path); !t.isEmpty() && t != trash()) {
        root = t;
        out = { QVariantMap { { QStringLiteral("label"), tl("Kosz") }, { QStringLiteral("path"), trash() } } };
    }
    QString at = root == QLatin1String("/") ? QString() : root;
    for (const QString &part : path.mid(root.size()).split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        at += QLatin1Char('/') + part;
        out << QVariantMap { { QStringLiteral("label"), part }, { QStringLiteral("path"), at } };
    }
    return out;
}

QString Places::resolve(const QString &typed, const QString &base)
{
    QString t = typed.trimmed();
    if (t.startsWith(QLatin1String("file:"))) t = QUrl(t).toLocalFile();
    if (t.startsWith(QLatin1String("trash:"))) return trash();
    if (t == QLatin1String("~") || t.startsWith(QLatin1String("~/"))) t = home() + t.mid(1);
    if (t.isEmpty()) return {};
    return QDir::cleanPath(QDir(base).absoluteFilePath(t));
}
