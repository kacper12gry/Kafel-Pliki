#include "app.h"
#include "images.h"

#include <QDir>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Kafel_UiPlugin)
Q_IMPORT_QML_PLUGIN(KafelPlikiPlugin)

void App::setup()
{
    QGuiApplication::setOrganizationName(QStringLiteral("kafel"));          // ~/.config/kafel/kafel-pliki.conf
    QGuiApplication::setApplicationName(QStringLiteral("kafel-pliki"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Pliki"));
    QGuiApplication::setDesktopFileName(QStringLiteral("kafel-pliki"));
    // bez motywu platformy (sesja Kafla) Qt nie zna katalogów ikon
    if (QIcon::themeSearchPaths().size() <= 1) {
        QStringList paths { QDir::homePath() + QStringLiteral("/.icons") };
        for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) paths << d + QStringLiteral("/icons");
        QIcon::setThemeSearchPaths(paths + QIcon::themeSearchPaths());
        QIcon::setFallbackSearchPaths(QIcon::fallbackSearchPaths() << QStringLiteral("/usr/share/pixmaps"));
    }
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
}

App::App(const QString &path, const QString &select)
{
    shell.startPath = path;
    shell.startSelect = select;
    const char *uri = "KafelPliki.Core";
    qmlRegisterSingletonInstance(uri, 1, 0, "Look", &look);
    qmlRegisterSingletonInstance(uri, 1, 0, "Shell", &shell);
    qmlRegisterSingletonInstance(uri, 1, 0, "Apps", &apps);
    qmlRegisterSingletonInstance(uri, 1, 0, "Places", &places);
    qmlRegisterSingletonInstance(uri, 1, 0, "FileOps", &ops);
    qmlRegisterSingletonInstance(uri, 1, 0, "Folder", &folder);
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider);
    engine.addImageProvider(QStringLiteral("thumb"), new ThumbProvider);
    engine.loadFromModule("KafelPliki", "Main");
}

App::~App() = default;

QQuickWindow *App::window() const { return qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)); }
