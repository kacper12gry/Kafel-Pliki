#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QHash>
#include <QJsonObject>
#include <QTimer>
#include <QVariantMap>

class QProcess;

// Okno wyboru plików dla innych programów: zaplecze portalu (kafel-pliki --portal, uruchamiane przez D-Bus).
// Każde okno to osobny proces kafel-pliki --choose – jego awaria nie psuje pozostałych ani samej usługi.
// Bez pracy usługa kończy się po chwili, więc nie przechodzi ze starym środowiskiem do następnej sesji.
class ChooserPortal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")
public:
    static constexpr const char *Name = "org.freedesktop.impl.portal.desktop.kafel-pliki";
    explicit ChooserPortal(QObject *host);
    static int run(int argc, char **argv);

    // prośba portalu → JSON dla src/chooser.h
    static QJsonObject request(const QString &kind, const QString &parent, const QString &title, const QVariantMap &options);
    static QVariantMap results(const QString &kind, const QJsonObject &answer, const QVariantMap &options);
    static QString plain(const QString &label);                  // bez podkreślenia skrótu: „_Otwórz” → „Otwórz”

public slots:
    uint OpenFile(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window, const QString &title,
                  const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);
    uint SaveFile(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window, const QString &title,
                  const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);
    uint SaveFiles(const QDBusObjectPath &handle, const QString &app_id, const QString &parent_window, const QString &title,
                   const QVariantMap &options, const QDBusMessage &message, QVariantMap &results);

private:
    void start(const QString &kind, const QDBusObjectPath &handle, const QString &parent, const QString &title, const QVariantMap &options, const QDBusMessage &message);
    int m_open = 0;
    QTimer m_idle;
};

// org.freedesktop.impl.portal.Request: program zrezygnował z prośby
class ChooserRequest : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    explicit ChooserRequest(QObject *host) : QDBusAbstractAdaptor(host) {}
signals:
    void closed();
public slots:
    void Close() { emit closed(); }
};
