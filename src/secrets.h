#pragma once

#include <QObject>
#include <QVariant>
#include <functional>

// Hasła serwerów w portfelu systemu (org.freedesktop.secrets: KWallet, GNOME Keyring). Wszystko w tle; zablokowany
// portfel, który sam musi o coś zapytać, to „brak hasła” – pytamy wtedy zwyczajnie.
class Secrets : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    void lookup(const QString &server, std::function<void(const QString &password)> done);      // "" – nie ma
    void store(const QString &server, const QString &password, std::function<void(bool ok)> done);
    void remove(const QString &server);

private:
    using Reply = std::function<void(const QVariantList &args, bool ok)>;
    void call(const QString &path, const char *iface, const char *method, const QVariantList &args, Reply done);
    void find(const QString &server, std::function<void(const QString &item)> done);
    void session(std::function<void(const QString &session)> done);
};
