#include "secrets.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QMap>

struct SecretValue { QDBusObjectPath session; QByteArray parameters, value; QString type; };       // (oayays)
Q_DECLARE_METATYPE(SecretValue)
using Attributes = QMap<QString, QString>;
Q_DECLARE_METATYPE(Attributes)
QDBusArgument &operator<<(QDBusArgument &a, const SecretValue &s) { a.beginStructure(); a << s.session << s.parameters << s.value << s.type; a.endStructure(); return a; }
const QDBusArgument &operator>>(const QDBusArgument &a, SecretValue &s) { a.beginStructure(); a >> s.session >> s.parameters >> s.value >> s.type; a.endStructure(); return a; }

static const char *Service = "org.freedesktop.Secret.Service", *Root = "/org/freedesktop/secrets";

static QVariant attributes(const QString &server)
{
    static const bool once = [] { qDBusRegisterMetaType<SecretValue>(); qDBusRegisterMetaType<Attributes>(); return true; }();
    Q_UNUSED(once)
    return QVariant::fromValue(Attributes { { QStringLiteral("application"), QStringLiteral("kafel-pliki") }, { QStringLiteral("server"), server } });
}

void Secrets::call(const QString &path, const char *iface, const char *method, const QVariantList &args, Reply done)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.secrets"), path, QLatin1String(iface), QLatin1String(method));
    m.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 20000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] {
        const QDBusMessage r = w->reply();
        w->deleteLater();
        done(r.arguments(), r.type() == QDBusMessage::ReplyMessage);
    });
}

void Secrets::session(std::function<void(const QString &)> done)
{
    // „plain”: hasło idzie tylko magistralą tego użytkownika
    call(QLatin1String(Root), Service, "OpenSession", { QStringLiteral("plain"), QVariant::fromValue(QDBusVariant(QString())) },
         [done](const QVariantList &a, bool ok) { done(ok && a.size() == 2 ? a.at(1).value<QDBusObjectPath>().path() : QString()); });
}

void Secrets::find(const QString &server, std::function<void(const QString &)> done)
{
    call(QLatin1String(Root), Service, "SearchItems", { attributes(server) }, [this, done](const QVariantList &a, bool ok) {
        if (!ok || a.size() != 2) { done({}); return; }
        const auto open = qdbus_cast<QList<QDBusObjectPath>>(a.at(0)), locked = qdbus_cast<QList<QDBusObjectPath>>(a.at(1));
        if (!open.isEmpty()) { done(open.first().path()); return; }
        if (locked.isEmpty()) { done({}); return; }
        call(QLatin1String(Root), Service, "Unlock", { QVariant::fromValue(locked) }, [done](const QVariantList &u, bool good) {
            const auto now = good && !u.isEmpty() ? qdbus_cast<QList<QDBusObjectPath>>(u.at(0)) : QList<QDBusObjectPath>();
            done(now.isEmpty() ? QString() : now.first().path());
        });
    });
}

void Secrets::lookup(const QString &server, std::function<void(const QString &)> done)
{
    find(server, [this, done](const QString &item) {
        if (item.isEmpty()) { done({}); return; }
        session([this, item, done](const QString &s) {
            if (s.isEmpty()) { done({}); return; }
            call(item, "org.freedesktop.Secret.Item", "GetSecret", { QVariant::fromValue(QDBusObjectPath(s)) }, [done](const QVariantList &a, bool ok) {
                done(ok && !a.isEmpty() ? QString::fromUtf8(qdbus_cast<SecretValue>(a.first()).value) : QString());
            });
        });
    });
}

void Secrets::store(const QString &server, const QString &password, std::function<void(bool)> done)
{
    session([this, server, password, done](const QString &s) {
        if (s.isEmpty()) { done(false); return; }
        const QVariantMap about { { QStringLiteral("org.freedesktop.Secret.Item.Label"), server }, { QStringLiteral("org.freedesktop.Secret.Item.Attributes"), attributes(server) } };
        const SecretValue v { QDBusObjectPath(s), {}, password.toUtf8(), QStringLiteral("text/plain; charset=utf8") };
        call(QLatin1String(Root) + QStringLiteral("/aliases/default"), "org.freedesktop.Secret.Collection", "CreateItem", { about, QVariant::fromValue(v), true },
             [done](const QVariantList &a, bool ok) { done(ok && !a.isEmpty() && a.first().value<QDBusObjectPath>().path().size() > 1); });
    });
}

void Secrets::remove(const QString &server)
{
    find(server, [this](const QString &item) { if (!item.isEmpty()) call(item, "org.freedesktop.Secret.Item", "Delete", {}, [](const QVariantList &, bool) {}); });
}
