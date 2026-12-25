#include "app.h"
#include "foreign.h"
#include "portal.h"
#include "translator.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

// Koniec programu nie może wisieć na zawieszonym dysku sieciowym: wątek, który z niego czyta, potrafi nie wrócić nigdy,
// a sprzątanie na niego czeka – program bez okna zostałby w tle na zawsze (a program, który prosił o plik – bez odpowiedzi).
static int leave(int code, int seconds)
{
    std::thread([=] { std::this_thread::sleep_for(std::chrono::seconds(seconds)); std::_Exit(code); }).detach();
    return code;
}

// Okno wyboru: prośba na wejściu, odpowiedź na wyjściu (chooser.h)
static int choose(QGuiApplication &app)
{
    QFile in, out;
    if (!in.open(stdin, QIODevice::ReadOnly) || !out.open(stdout, QIODevice::WriteOnly)) return 1;
    const QJsonObject request = QJsonDocument::fromJson(in.readAll()).object();
    if (request.isEmpty()) return 1;
    Chooser first;
    first.setRequest(request);
    app.setApplicationDisplayName(QLatin1String(""));             // tytuł okna to tytuł z prośby, bez „— Pliki”
    App pliki(first.startFolder(), {}, request);
    if (!pliki.window()) return 1;
    QObject::connect(&pliki.chooser, &Chooser::finished, &app, [&](const QJsonObject &answer) {
        if (!answer.isEmpty()) out.write(QJsonDocument(answer).toJson(QJsonDocument::Compact));
        out.flush();
        pliki.window()->hide();
        QCoreApplication::exit(0);
    });
    Foreign::setParent(pliki.window(), request.value(QLatin1String("parent")).toString());
    return leave(app.exec(), 1);                                  // odpowiedź już poszła
}

int main(int argc, char *argv[])
{
    if (argc == 2 && !std::strcmp(argv[1], "--portal")) return ChooserPortal::run(argc, argv);
    QGuiApplication app(argc, argv);
    App::setup();
    QGuiApplication::setApplicationVersion(QStringLiteral(PLIKI_VERSION));

    if (argc == 2 && !std::strcmp(argv[1], "--choose")) { QDir::setCurrent(Places::home()); return choose(app); }

    QCommandLineParser parser;
    parser.setApplicationDescription(tl("Menedżer plików Kafla"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(tl("katalog"), tl("Katalog do otwarcia; plik – jego katalog z zaznaczonym plikiem"));
    parser.process(app);

    QString path = Places::resolve(parser.positionalArguments().value(0), QDir::currentPath()), select;
    if (path.isEmpty()) path = Places::home();
    else if (const QFileInfo i(path); i.exists() && !i.isDir()) { select = path; path = i.path(); }

    QDir::setCurrent(Places::home());       // inaczej program blokowałby wysunięcie dysku, z którego go uruchomiono
    App pliki(path, select);
    if (!pliki.window()) return 1;
    return leave(app.exec(), 10);                                 // przerwane kopiowanie ma czas posprzątać po sobie
}
