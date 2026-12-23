#include "app.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    App::setup();
    QGuiApplication::setApplicationVersion(QStringLiteral(PLIKI_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Menedżer plików Kafla"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("katalog"), QStringLiteral("Katalog do otwarcia; plik – jego katalog z zaznaczonym plikiem"));
    parser.process(app);

    QString path = Places::resolve(parser.positionalArguments().value(0), QDir::currentPath()), select;
    if (path.isEmpty()) path = Places::home();
    else if (const QFileInfo i(path); i.exists() && !i.isDir()) { select = path; path = i.path(); }

    QDir::setCurrent(Places::home());       // inaczej program blokowałby wysunięcie dysku, z którego go uruchomiono
    App pliki(path, select);
    if (!pliki.window()) return 1;
    return app.exec();
}
