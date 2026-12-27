#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

// Programy (pliki .desktop) i to, czym otwierać jakie pliki (mimeapps.list) – według specyfikacji freedesktop, bez KIO
// i gio: program rusza od razu, bez pytania usług innego pulpitu. Pliki programów nie są wykonywane, tylko otwierane.
class Apps : public QObject
{
    Q_OBJECT
public:
    struct App {
        QString id, name, icon, exec, dir, file;
        QStringList mimes;
        bool terminal = false, noDisplay = false;
    };
    struct Command { QString program; QStringList args; };

    explicit Apps(QObject *parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE static QString mimeOf(const QString &path);                   // także po treści
    Q_INVOKABLE QVariantMap defaultFor(const QString &mime);                  // { id, name, icon } albo {}
    Q_INVOKABLE QVariantList appsFor(const QString &mime);                    // domyślny pierwszy
    Q_INVOKABLE QVariantList allApps();
    Q_INVOKABLE QStringList open(const QStringList &paths);                   // domyślnymi; zwraca błędy
    Q_INVOKABLE QString openWith(const QStringList &paths, const QString &id);  // "" albo błąd
    // Skrót programu (plik .desktop) leżący w dowolnym katalogu: { id, name, icon, exec, trusted } albo {}.
    // trusted: to samo co zainstalowany program albo użytkownik już go zatwierdził (skrót treści w ustawieniach).
    Q_INVOKABLE QVariantMap launcher(const QString &path);
    Q_INVOKABLE void trustLauncher(const QString &path);
    Q_INVOKABLE QString launch(const QString &path);                          // "" albo błąd
    Q_INVOKABLE bool setDefault(const QString &mime, const QString &id);
    Q_INVOKABLE QString openTerminal(const QString &dir);
    Q_INVOKABLE void newWindow(const QString &dir);
    static void run(const QString &command);                                  // gotowe polecenie z Disks

    static QStringList splitExec(const QString &exec);
    static QList<Command> commands(const App &app, const QStringList &paths);

private:
    static bool parse(const QString &file, App *app);
    static QString run(const App &app, const QStringList &paths);
    void load();                // przy każdym użyciu, gdy katalogi się zmieniły
    QString defaultId(const QString &mime);
    QStringList idsFor(const QString &mime);
    static QStringList chain(const QString &mime);
    QVariantMap describe(const QString &id) const;

    QHash<QString, App> m_apps;
    QHash<QString, QStringList> m_byMime;
    struct Lists { QHash<QString, QStringList> defaults, added, removed; };
    QList<Lists> m_lists;
    QString m_stamp;
};
