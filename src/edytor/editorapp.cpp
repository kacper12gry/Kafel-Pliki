#include "editorapp.h"
#include "iconprovider.h"
#include "icontheme.h"
#include "translator.h"

#include <QGuiApplication>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Kafel_UiPlugin)
Q_IMPORT_QML_PLUGIN(KafelEdytorPlugin)

void EditorApp::setup()
{
    Translator::install(qApp);
    QGuiApplication::setOrganizationName(QStringLiteral("kafel"));
    QGuiApplication::setApplicationName(QStringLiteral("kafel-edytor"));
    QGuiApplication::setApplicationDisplayName(tl("Edytor tekstu"));
    QGuiApplication::setDesktopFileName(QStringLiteral("kafel-edytor"));
    IconTheme::setupPaths();
}

EditorApp::EditorApp(const QStringList &paths)
{
    const char *uri = "KafelEdytor.Core";
    qmlRegisterSingletonInstance(uri, 1, 0, "Shell", &shell);
    qmlRegisterSingletonInstance(uri, 1, 0, "Editor", &editor);
    qmlRegisterUncreatableType<Document>(uri, 1, 0, "Document", QStringLiteral("Editor.newText()"));
    qmlRegisterType<Gutter>(uri, 1, 0, "Gutter");
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider(QStringLiteral("text-x-generic")));
    const int recovered = editor.recover();
    engine.setInitialProperties({ { QStringLiteral("startPaths"), paths }, { QStringLiteral("recovered"), recovered } });
    engine.loadFromModule("KafelEdytor", "EditorWindow");
}
