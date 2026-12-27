#include "viewer.h"
#include "translator.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QUrl>
#include <cstdio>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    Viewer::setup();
    QGuiApplication::setApplicationVersion(QStringLiteral(PLIKI_VERSION));
    QCommandLineParser parser;
    parser.setApplicationDescription(tl("Przeglądarka zdjęć Kafla"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(tl("zdjęcia"), tl("Zdjęcie (także reszta jego katalogu), kilka zdjęć albo katalog"));
    parser.process(app);

    QStringList paths;
    for (const QString &a : parser.positionalArguments()) {
        const QString p = a.startsWith(QLatin1String("file:")) ? QUrl(a).toLocalFile() : QFileInfo(a).absoluteFilePath();
        if (QFileInfo::exists(p)) paths << p; else std::fprintf(stderr, "%s: %s\n", qPrintable(p), qPrintable(tl("nie ma takiego pliku")));
    }
    if (paths.isEmpty()) {
        if (!parser.positionalArguments().isEmpty()) return 1;
        const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        paths << (QFileInfo(pictures).isDir() ? pictures : QDir::homePath());
    }
    QDir::setCurrent(QDir::homePath());                     // nie blokuj wysunięcia dysku
    Viewer viewer(paths);
    if (!viewer.window()) return 1;
    return app.exec();
}
