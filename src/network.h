#pragma once

#include "secrets.h"

#include <QHash>
#include <QObject>
#include <QSettings>
#include <QUrl>
#include <QVariantList>

// Udziały sieciowe (SMB, SFTP, WebDAV, FTP, NFS) jako zwykłe katalogi: montuje je kio-fuse przez D-Bus, bez uprawnień
// administratora. Tu jest tylko lista serwerów w panelu i łączenie. Hasło nigdy nie trafia do ustawień ani do ścieżki.
class Network : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList places READ places NOTIFY changed)          // { id (adres), label, path ("" – niepołączony), busy }
public:
    explicit Network(QObject *parent = nullptr);
    QVariantList places() const;
    QHash<QString, QString> roots() const;                              // ścieżka → nazwa, dla paska ścieżki

    struct Address { QUrl url; QString error; };
    static Address parse(const QString &typed);                         // smb://nas/filmy, \\nas\filmy, nas/filmy, https://…
    static QString labelOf(const QUrl &url);
    Q_INVOKABLE static bool isAddress(const QString &typed);            // wpisane w pasku ścieżki: adres czy ścieżka
    // udział sieciowy albo telefon: bez kosza, odczyt potrafi trwać – nigdy w wątku okna
    Q_INVOKABLE static bool remote(const QString &path);
    static bool phone(const QString &path);        // telefon albo aparat przez kafel-mtp
    Q_INVOKABLE static QVariantMap split(const QString &id);            // { address, user } – pola okna łączenia
    Q_INVOKABLE bool available() const;                                 // jest kio-fuse

    Q_INVOKABLE void connectTo(const QString &typed, const QString &user, const QString &password, bool remember);
    Q_INVOKABLE void open(const QString &id);
    Q_INVOKABLE void giveUp();                                          // wynik trwającego łączenia już nikogo nie obchodzi
    Q_INVOKABLE void forget(const QString &id);
    Q_INVOKABLE bool keepFolder(const QString &path);                   // katalog z udziału do panelu

signals:
    void changed();
    void opened(const QString &path);
    void failed(const QString &id, const QString &message);
    void passwordNotSaved();

private:
    void mount(const QUrl &url, const QString &password, bool remember, bool known);
    void add(const QUrl &url, bool secret);
    void save();
    struct Server { QUrl url; bool secret = false; };
    QList<Server> m_servers;
    QHash<QString, QString> m_paths;
    QString m_busy;
    int m_serial = 0;
    QSettings m_settings;
    Secrets m_secrets;
};
