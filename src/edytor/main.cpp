#include "editorapp.h"
#include "translator.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QUrl>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    EditorApp::setup();
    QGuiApplication::setApplicationVersion(QStringLiteral(PLIKI_VERSION));
    QCommandLineParser parser;
    parser.setApplicationDescription(tl("Edytor tekstu Kafla"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(tl("pliki"), tl("Pliki do otwarcia; nieistniejący powstanie przy zapisie"));
    parser.process(app);

    QStringList paths;
    for (const QString &a : parser.positionalArguments()) paths << (a.startsWith(QLatin1String("file:")) ? QUrl(a).toLocalFile() : QFileInfo(a).absoluteFilePath());
    QDir::setCurrent(QDir::homePath());                     // nie blokuj wysunięcia dysku
    EditorApp editor(paths);
    if (!editor.window()) return 1;
    return app.exec();
}
