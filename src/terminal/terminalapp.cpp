#include "terminalapp.h"
#include "iconprovider.h"
#include "icontheme.h"
#include "terminal.h"
#include "translator.h"

#include <QDir>
#include <QGuiApplication>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(Kafel_UiPlugin)
Q_IMPORT_QML_PLUGIN(KafelTerminalPlugin)

void TerminalApp::setup()
{
    Translator::install(qApp);
    QGuiApplication::setOrganizationName(QStringLiteral("kafel"));
    QGuiApplication::setApplicationName(QStringLiteral("kafel-terminal"));
    QGuiApplication::setApplicationDisplayName(tl("Terminal"));
    QGuiApplication::setDesktopFileName(QStringLiteral("kafel-terminal"));
    IconTheme::setupPaths();
}

bool TerminalApp::parse(const QStringList &args, QStringList *command, QString *dir)
{
    for (qsizetype i = 0; i < args.size(); ++i) {
        const QString &a = args[i];
        if (a == QLatin1String("-e") || a == QLatin1String("-x") || a == QLatin1String("--")) { *command = args.mid(i + 1); return true; }
        if (a == QLatin1String("--workdir") && i + 1 < args.size()) *dir = QDir(args[++i]).absolutePath();
        else if (a.startsWith(QLatin1String("--workdir="))) *dir = QDir(a.mid(10)).absolutePath();
        else return false;
    }
    return true;
}

TerminalApp::TerminalApp(const QStringList &command, const QString &dir)
{
    const char *uri = "KafelTerminal.Core";
    qmlRegisterSingletonInstance(uri, 1, 0, "Shell", &shell);
    qmlRegisterType<Terminal>(uri, 1, 0, "Terminal");
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider(QStringLiteral("utilities-terminal")));
    engine.setInitialProperties({ { QStringLiteral("startCommand"), command }, { QStringLiteral("startDir"), dir.isEmpty() ? QDir::homePath() : dir } });
    engine.loadFromModule("KafelTerminal", "TerminalWindow");
}
