#include "network.h"
#include "translator.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>

static QString idOf(const QUrl &u) { return u.toString(QUrl::RemovePassword | QUrl::FullyEncoded); }
static QString serverOf(const QUrl &u) { return u.toString(QUrl::RemovePassword | QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::FullyEncoded); }

Network::Network(QObject *parent) : QObject(parent)
{
    const QStringList secrets = m_settings.value(QStringLiteral("networkSecrets")).toStringList();
    for (const QString &id : m_settings.value(QStringLiteral("network")).toStringList())
        if (const Address a = parse(id); a.error.isEmpty()) m_servers << Server { a.url, secrets.contains(id) };
}

void Network::save()
{
    QStringList ids, secrets;
    for (const Server &v : std::as_const(m_servers)) { ids << idOf(v.url); if (v.secret) secrets << idOf(v.url); }
    m_settings.setValue(QStringLiteral("network"), ids);
    m_settings.setValue(QStringLiteral("networkSecrets"), secrets);        // same adresy: do których hasło jest w portfelu
    emit changed();
}

QString Network::labelOf(const QUrl &url)
{
    const QString last = url.path().section(QLatin1Char('/'), -1, -1, QString::SectionSkipEmpty);
    return last.isEmpty() ? url.host() : tl("%1 na %2").arg(last, url.host());
}

QVariantList Network::places() const
{
    QVariantList out;
    for (const Server &s : m_servers) {
        const QString id = idOf(s.url);
        out << QVariantMap { { QStringLiteral("id"), id }, { QStringLiteral("label"), labelOf(s.url) }, { QStringLiteral("path"), m_paths.value(id) }, { QStringLiteral("busy"), m_busy == id } };
    }
    return out;
}

QHash<QString, QString> Network::roots() const
{
    QHash<QString, QString> r;
    for (auto it = m_paths.begin(); it != m_paths.end(); ++it) r.insert(it.value(), labelOf(QUrl(it.key())));
    return r;
}

Network::Address Network::parse(const QString &typed)
{
    static const QHash<QString, QString> schemes {
        { QStringLiteral("smb"), QStringLiteral("smb") }, { QStringLiteral("cifs"), QStringLiteral("smb") }, { QStringLiteral("sftp"), QStringLiteral("sftp") },
        { QStringLiteral("ssh"), QStringLiteral("sftp") }, { QStringLiteral("ftp"), QStringLiteral("ftp") }, { QStringLiteral("ftps"), QStringLiteral("ftps") },
        { QStringLiteral("nfs"), QStringLiteral("nfs") }, { QStringLiteral("webdav"), QStringLiteral("webdav") }, { QStringLiteral("webdavs"), QStringLiteral("webdavs") },
        { QStringLiteral("dav"), QStringLiteral("webdav") }, { QStringLiteral("davs"), QStringLiteral("webdavs") }, { QStringLiteral("http"), QStringLiteral("webdav") },
        { QStringLiteral("https"), QStringLiteral("webdavs") } };
    QString t = typed.trimmed();
    if (t.startsWith(QLatin1String("\\\\"))) t.replace(QLatin1Char('\\'), QLatin1Char('/'));        // tak podaje to Windows
    if (t.isEmpty()) return { {}, tl("Podaj adres serwera.") };
    if (t.startsWith(QLatin1String("//"))) t.prepend(QLatin1String("smb:"));
    else if (!t.contains(QLatin1String("://"))) t.prepend(QLatin1String("smb://"));
    QUrl u(t);
    const QString scheme = schemes.value(u.scheme());
    if (u.isValid() && !u.scheme().isEmpty() && scheme.isEmpty()) return { {}, tl("Nieobsługiwany rodzaj serwera: %1.").arg(u.scheme()) };
    if (!u.isValid() || u.host().isEmpty()) return { {}, tl("To nie wygląda na adres serwera.") };
    u.setScheme(scheme);
    u.setQuery(QString());
    u.setFragment(QString());
    QString path = QDir::cleanPath(QLatin1Char('/') + u.path(QUrl::FullyDecoded));
    while (path.startsWith(QLatin1String("//"))) path.remove(0, 1);
    u.setPath(path, QUrl::DecodedMode);
    return { u, {} };
}

bool Network::isAddress(const QString &typed)
{
    const QString t = typed.trimmed();
    if (t.startsWith(QLatin1String("\\\\"))) return true;
    const qsizetype i = t.indexOf(QLatin1String("://"));
    return i > 0 && !t.left(i).contains(QLatin1Char('/')) && !t.startsWith(QLatin1String("file:")) && !t.startsWith(QLatin1String("trash:"));
}

bool Network::remote(const QString &path)
{
    static const QString run = qEnvironmentVariable("XDG_RUNTIME_DIR");
    return !run.isEmpty() && (path.startsWith(run + QStringLiteral("/kio-fuse-")) || phone(path));
}

bool Network::phone(const QString &path)
{
    static const QString run = qEnvironmentVariable("XDG_RUNTIME_DIR");
    return !run.isEmpty() && path.startsWith(run + QStringLiteral("/kafel-mtp/"));
}

QVariantMap Network::split(const QString &id)
{
    QUrl u(id);
    const QString user = u.userName();
    u.setUserInfo(QString());
    return { { QStringLiteral("address"), u.toString(QUrl::PrettyDecoded) }, { QStringLiteral("user"), user } };
}

bool Network::available() const
{
    const QString name = QStringLiteral("org.kde.KIOFuse");
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    return bus && (bus->isServiceRegistered(name) || bus->activatableServiceNames().value().contains(name));
}

void Network::connectTo(const QString &typed, const QString &user, const QString &password, bool remember)
{
    Address a = parse(typed);
    if (!a.error.isEmpty()) { emit failed(typed, a.error); return; }
    const QString secret = password.isEmpty() ? a.url.password(QUrl::FullyDecoded) : password;
    a.url.setPassword(QString());
    if (!user.trimmed().isEmpty()) a.url.setUserName(user.trimmed(), QUrl::DecodedMode);
    mount(a.url, secret, remember, false);
}

void Network::open(const QString &id)
{
    for (const Server &s : std::as_const(m_servers)) {
        if (idOf(s.url) != id) continue;
        if (!s.secret || m_paths.contains(id)) { mount(s.url, {}, false, true); return; }
        m_busy = id;
        const int serial = ++m_serial;
        emit changed();
        m_secrets.lookup(serverOf(s.url), [this, url = s.url, serial](const QString &p) { if (serial == m_serial) mount(url, p, false, true); });
        return;
    }
}

void Network::mount(const QUrl &url, const QString &password, bool remember, bool known)
{
    const QString id = idOf(url);
    if (!available()) { emit failed(id, tl("Do połączenia potrzebny jest pakiet kio-fuse.")); return; }
    const int serial = ++m_serial;
    m_busy = id;
    emit changed();
    QUrl full = url;
    if (!password.isEmpty()) full.setPassword(password, QUrl::DecodedMode);
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KIOFuse"), QStringLiteral("/org/kde/KIOFuse"), QStringLiteral("org.kde.KIOFuse.VFS"), QStringLiteral("mountUrl"));
    m << full.toString(QUrl::FullyEncoded);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 90000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [=, this] {
        const QDBusPendingReply<QString> r = *w;
        w->deleteLater();
        if (serial != m_serial) return;                                 // zrezygnowano albo łączy się już z czymś innym
        m_busy.clear();
        if (r.isError()) {
            qInfo("kafel-pliki: %s", qPrintable(r.error().message()));  // kio-fuse nie podaje hasła; sam opis bywa mylący
            m_paths.remove(id);
            emit changed();
            emit failed(id, r.error().type() == QDBusError::NoReply ? tl("Serwer nie odpowiada.")
                                                                    : tl("Nie udało się połączyć. Sprawdź adres, nazwę użytkownika i hasło."));
            return;
        }
        const QString path = QDir::cleanPath(r.value());
        m_paths.insert(id, path);
        if (!known) add(url, remember && !password.isEmpty());
        else emit changed();
        if (remember && !password.isEmpty())
            m_secrets.store(serverOf(url), password, [this, id](bool ok) {
                if (ok) return;
                for (Server &s : m_servers) if (idOf(s.url) == id) s.secret = false;
                save();
                emit passwordNotSaved();
            });
        emit opened(path);
    });
}

void Network::add(const QUrl &url, bool secret)
{
    for (Server &s : m_servers) if (s.url == url) { s.secret = s.secret || secret; save(); return; }
    m_servers << Server { url, secret };
    save();
}

void Network::giveUp()
{
    ++m_serial;
    if (m_busy.isEmpty()) return;
    m_busy.clear();
    emit changed();
}

void Network::forget(const QString &id)
{
    for (int i = 0; i < m_servers.size(); ++i) {
        if (idOf(m_servers.at(i).url) != id) continue;
        const Server gone = m_servers.takeAt(i);
        const bool shared = std::any_of(m_servers.cbegin(), m_servers.cend(), [&](const Server &s) { return s.secret && serverOf(s.url) == serverOf(gone.url); });
        if (gone.secret && !shared) m_secrets.remove(serverOf(gone.url));
        save();
        return;
    }
}

bool Network::keepFolder(const QString &path)
{
    for (auto it = m_paths.cbegin(); it != m_paths.cend(); ++it) {
        if (path != it.value() && !path.startsWith(it.value() + QLatin1Char('/'))) continue;
        QUrl u(it.key());
        const bool secret = std::any_of(m_servers.cbegin(), m_servers.cend(), [&](const Server &s) { return s.secret && serverOf(s.url) == serverOf(u); });
        u.setPath(QDir::cleanPath(u.path(QUrl::FullyDecoded) + path.mid(it.value().size())), QUrl::DecodedMode);
        m_paths.insert(idOf(u), path);
        add(u, secret);
        return true;
    }
    return false;
}
