#include "app.h"
#include "translator.h"
#include "thumbs.h"
#include "fileicons.h"          // Kafel-Ui
#include "iconprovider.h"
#include "icontheme.h"

#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Kafel_UiPlugin)
Q_IMPORT_QML_PLUGIN(KafelPlikiPlugin)

void App::setup()
{
    Translator::install(qApp);
    QGuiApplication::setOrganizationName(QStringLiteral("kafel"));          // ~/.config/kafel/kafel-pliki.conf
    QGuiApplication::setApplicationName(QStringLiteral("kafel-pliki"));
    QGuiApplication::setApplicationDisplayName(tl("Pliki"));
    QGuiApplication::setDesktopFileName(QStringLiteral("kafel-pliki"));
    IconTheme::setupPaths();
}

App::App(const QString &path, const QString &select, const QJsonObject &choose, bool desktop)
{
    chooser.setRequest(choose);
    shell.startPath = path;
    shell.startSelect = select;
    const char *uri = "KafelPliki.Core";
    qmlRegisterSingletonInstance(uri, 1, 0, "Shell", &shell);
    qmlRegisterSingletonInstance(uri, 1, 0, "Chooser", &chooser);
    qmlRegisterSingletonInstance(uri, 1, 0, "DesktopLink", &link);
    qmlRegisterSingletonInstance(uri, 1, 0, "Apps", &apps);
    qmlRegisterSingletonInstance(uri, 1, 0, "Places", &places);
    qmlRegisterSingletonInstance(uri, 1, 0, "Network", &network);
    const auto roots = [this] {     // miejsca, od których zaczyna się ścieżka nad plikami
        QHash<QString, QString> r = network.roots();
        for (const QVariant &d : disks.drives()) {
            const QVariantMap v = d.toMap().value(QStringLiteral("volumes")).toList().value(0).toMap();
            if (const QString p = v.value(QStringLiteral("path")).toString(); Network::remote(p)) r.insert(p, v.value(QStringLiteral("label")).toString());
        }
        places.network = r;
    };
    QObject::connect(&network, &Network::changed, &places, roots);
    QObject::connect(&disks, &Disks::changed, &places, roots);
    QObject::connect(&disks, &Disks::partitionsWanted, &apps, [this](const QString &command) { apps.run(command); });
    qmlRegisterSingletonInstance(uri, 1, 0, "FileOps", &ops);
    qmlRegisterSingletonInstance(uri, 1, 0, "FolderLook", &look);
    qmlRegisterSingletonInstance(uri, 1, 0, "Folder", &folder);
    qmlRegisterSingletonInstance(uri, 1, 0, "SecondFolder", &second);
    qmlRegisterSingletonInstance(uri, 1, 0, "Disks", &disks);
    disks.start(false);             // montowaniem samemu zajmuje się pulpit
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider(QStringLiteral("text-x-generic")));
    engine.addImageProvider(QStringLiteral("thumb"), new ThumbProvider);
    engine.addImageProvider(QStringLiteral("kafel-file"), new FileIcons);
    engine.loadFromModule("KafelPliki", desktop ? "Desktop" : "Main");
}

App::~App() = default;

QString App::desktopDir()
{
    const QString d = QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    if (d.isEmpty() || d == QDir::cleanPath(QDir::homePath())) return {};
    QDir().mkpath(d);
    return d;
}

QQuickWindow *App::window() const { return qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)); }
