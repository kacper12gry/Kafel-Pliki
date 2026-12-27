#include "viewer.h"
#include "iconprovider.h"
#include "icontheme.h"
#include "thumbs.h"
#include "translator.h"

#include <QGuiApplication>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Kafel_UiPlugin)
Q_IMPORT_QML_PLUGIN(KafelZdjeciaPlugin)

void Viewer::setup()
{
    Translator::install(qApp);
    QGuiApplication::setOrganizationName(QStringLiteral("kafel"));
    QGuiApplication::setApplicationName(QStringLiteral("kafel-zdjecia"));
    QGuiApplication::setApplicationDisplayName(tl("Zdjęcia"));
    QGuiApplication::setDesktopFileName(QStringLiteral("kafel-zdjecia"));
    IconTheme::setupPaths();
}

Viewer::Viewer(const QStringList &paths)
{
    const char *uri = "KafelZdjecia.Core";
    qmlRegisterSingletonInstance(uri, 1, 0, "Shell", &shell);
    qmlRegisterSingletonInstance(uri, 1, 0, "FileOps", &ops);
    qmlRegisterSingletonInstance(uri, 1, 0, "Photos", &photos);
    // przywracane z kosza zdjęcie, którego nazwę zajął już inny plik: oba zostają
    QObject::connect(&ops, &FileOps::conflict, &ops, [this] { ops.answer(FileOps::KeepBoth, true); });
    QObject::connect(&ops, &FileOps::finished, &photos, &Photos::recheck);
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider(QStringLiteral("image-x-generic")));
    engine.addImageProvider(QStringLiteral("thumb"), new ThumbProvider);
    engine.addImageProvider(QStringLiteral("photo"), new PhotoProvider);
    photos.open(paths);
    engine.loadFromModule("KafelZdjecia", "Viewer");
}
