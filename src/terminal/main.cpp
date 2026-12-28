#include "terminalapp.h"
#include "translator.h"

#include <QDir>
#include <QGuiApplication>

#include <cstdio>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    TerminalApp::setup();
    QGuiApplication::setApplicationVersion(QStringLiteral(PLIKI_VERSION));
    QStringList command;
    QString dir = QDir::currentPath();
    const QStringList args = app.arguments().mid(1);
    if (!TerminalApp::parse(args, &command, &dir)) {
        const bool version = args.contains(QStringLiteral("--version")) || args.contains(QStringLiteral("-v")), help = args.contains(QStringLiteral("--help")) || args.contains(QStringLiteral("-h"));
        std::fputs(qPrintable(version ? QStringLiteral("kafel-terminal " PLIKI_VERSION "\n")
                                      : tl("Użycie: kafel-terminal [--workdir KATALOG] [-e POLECENIE ARGUMENTY…]") + QLatin1Char('\n')), version || help ? stdout : stderr);
        return version || help ? 0 : 1;
    }
    QDir::setCurrent(QDir::homePath());                     // nie blokuj wysunięcia dysku
    TerminalApp terminal(command, dir);
    if (!terminal.window()) return 1;
    return app.exec();
}
