#include "home.h"
#include "app.h"
#include "portal.h"

#include <QImage>
#include <QJsonArray>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>

// Okno wyboru plików (kafel-pliki --choose) obsługiwane myszą i klawiaturą oraz tłumaczenie próśb portalu
class TestChooser : public QObject
{
    Q_OBJECT
    QString d;
    int n = 0;
    std::unique_ptr<App> app;
    std::unique_ptr<QSignalSpy> spy;
    QQuickWindow *w = nullptr;

    void start(QJsonObject r)
    {
        spy.reset(); app.reset();
        if (!r.contains("folder")) r.insert("folder", d);
        app = std::make_unique<App>(r.value("folder").toString(), QString(), r);
        w = app->window();
        QVERIFY(w);
        w->resize(900, 600);
        w->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(w));
        spy = std::make_unique<QSignalSpy>(&app->chooser, &Chooser::finished);
        QTRY_VERIFY(!app->folder.loading());
        QTest::qWait(60);
    }
    QStringList names() const { QStringList l; for (int i = 0; i < app->folder.count(); ++i) l << app->folder.get(i).value("name").toString(); return l; }
    QQuickItem *item(const char *name)
    {
        QList<QQuickItem *> todo { w->contentItem() };
        while (!todo.isEmpty()) { QQuickItem *i = todo.takeLast(); if (i->objectName() == QLatin1String(name)) return i; todo << i->childItems(); }
        return nullptr;
    }
    void press(const char *name) { QQuickItem *i = item(name); QVERIFY2(i, name); QTest::mouseClick(w, Qt::LeftButton, {}, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint()); }
    QPoint cell(const char *name)
    {
        QQuickItem *it = nullptr;
        QMetaObject::invokeMethod(w->findChild<QQuickItem *>("files"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, app->folder.indexOf(app->folder.path() + "/" + QString::fromUtf8(name))));
        if (!it) { qWarning("brak elementu %s", name); return {}; }
        return it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint();
    }
    void click(const char *name, Qt::KeyboardModifiers m = {}) { QTest::mouseClick(w, Qt::LeftButton, m, cell(name)); }
    void key(Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(w, k, m); }
    void type(const QString &s) { for (const QChar c : s) QTest::keyClick(w, c.toLatin1()); }
    bool dialog() { return qvariant_cast<QObject *>(w->property("dialogs"))->property("open").toBool(); }
    QStringList paths() const { return spy->isEmpty() ? QStringList("<nic>") : spy->last().at(0).toJsonObject().value("paths").toVariant().toStringList(); }
    void shot(const char *name)
    {
        const QString dir = qEnvironmentVariable("KAFEL_PLIKI_SHOTS");
        if (!dir.isEmpty()) { QTest::qWait(300); QVERIFY(w->grabWindow().save(dir + "/" + name + ".png")); }
    }
    static QJsonArray filters()
    {
        return { QJsonObject { { "name", "Obrazy" }, { "globs", QJsonArray { "*.[pP][nN][gG]" } }, { "mimes", QJsonArray { "image/jpeg" } } },
                 QJsonObject { { "name", "Tekst" }, { "globs", QJsonArray() }, { "mimes", QJsonArray { "text/*" } } },
                 QJsonObject { { "name", "Wszystko" }, { "globs", QJsonArray { "*" } }, { "mimes", QJsonArray() } } };
    }

private slots:
    void init()
    {
        d = QDir::homePath() + "/w" + QString::number(++n);
        for (const char *f : { "a.png", "b.JPG", "c.txt", "e.bin", "Kat/w środku.png" }) put(d + "/" + QString::fromUtf8(f));
        QImage im(40, 30, QImage::Format_RGB32);
        im.fill(Qt::darkCyan);
        QVERIFY(im.save(d + "/a.png") && im.save(d + "/b.JPG", "JPG") && im.save(d + "/Kat/w środku.png"));
    }
    void cleanupTestCase() { spy.reset(); app.reset(); }

    void openOne()
    {
        start({ { "mode", "open" }, { "title", "Wybierz obraz" }, { "accept", "Wyślij" }, { "filters", filters() } });
        QCOMPARE(w->title(), QString("Wybierz obraz"));
        QCOMPARE(names(), QStringList({ "Kat", "a.png", "b.JPG" }));          // katalogi zawsze
        press("chooserAccept");
        QCOMPARE(spy->size(), 0);                                             // nic nie wybrane
        app->chooser.setProperty("filter", 1);
        QCOMPARE(names(), QStringList({ "Kat", "c.txt" }));
        app->chooser.setProperty("filter", 0);
        click("a.png"); click("b.JPG", Qt::ControlModifier);
        press("chooserAccept");
        QCOMPARE(spy->size(), 0);                                             // miał być jeden
        click("a.png");
        shot("40-otworz");
        press("chooserAccept");
        QCOMPARE(paths(), QStringList(d + "/a.png"));
        QCOMPARE(spy->last().at(0).toJsonObject().value("filter").toInt(), 0);
        QVERIFY(QFile::exists(d + "/a.png"));
    }
    void enterFolderAndDoubleClick()
    {
        start({ { "mode", "open" } });
        click("Kat");
        press("chooserAccept");                                               // katalog: wejście, nie wybór
        QTRY_COMPARE(app->folder.path(), d + "/Kat");
        QTRY_COMPARE(app->folder.count(), 1);
        QTest::qWait(60);
        QCOMPARE(spy->size(), 0);
        QTest::mouseDClick(w, Qt::LeftButton, {}, cell("w środku.png"));
        QCOMPARE(paths(), QStringList(d + "/Kat/w środku.png"));
    }
    void openMany()
    {
        start({ { "mode", "open" }, { "multiple", true } });
        click("a.png"); click("c.txt", Qt::ControlModifier);
        press("chooserAccept");
        QCOMPARE(paths(), QStringList({ d + "/a.png", d + "/c.txt" }));
        start({ { "mode", "open" }, { "multiple", true }, { "filters", filters() } });
        key(Qt::Key_A, Qt::ControlModifier);                                  // z katalogiem: wracają same pliki
        QCOMPARE(app->folder.selectedCount(), 3);
        press("chooserAccept");
        QCOMPARE(paths(), QStringList({ d + "/a.png", d + "/b.JPG" }));
    }
    void nothingIsDeleted()
    {
        start({ { "mode", "open" }, { "multiple", true } });
        click("a.png");
        key(Qt::Key_Delete); key(Qt::Key_Delete, Qt::ShiftModifier); key(Qt::Key_X, Qt::ControlModifier);
        key(Qt::Key_F3); key(Qt::Key_T, Qt::ControlModifier);
        QTest::qWait(150);
        QVERIFY(!dialog() && QFile::exists(d + "/a.png"));
        QVERIFY(!w->property("split").toBool());
        key(Qt::Key_Escape);
        QCOMPARE(spy->size(), 1);
        QVERIFY(spy->last().at(0).toJsonObject().isEmpty());                  // rezygnacja
    }
    void closingCancels()
    {
        start({ { "mode", "save" }, { "name", "x" } });
        w->close();
        QCOMPARE(spy->size(), 1);
        QVERIFY(spy->last().at(0).toJsonObject().isEmpty());
    }
    void save()
    {
        const QJsonArray choices { QJsonObject { { "id", "enc" }, { "label", "Kodowanie" }, { "value", "utf8" }, { "options", QJsonArray { QJsonObject { { "id", "utf8" }, { "label", "UTF-8" } }, QJsonObject { { "id", "l2" }, { "label", "ISO 8859-2" } } } } },
                                   QJsonObject { { "id", "ro" }, { "label", "Tylko do odczytu" }, { "value", "false" }, { "options", QJsonArray() } } };
        start({ { "mode", "save" }, { "name", "raport.pdf" }, { "choices", choices } });
        shot("41-zapisz");
        type("nowy");                                                         // zaznaczona nazwa bez rozszerzenia
        app->chooser.setChoice("enc", "l2");
        key(Qt::Key_Return);
        QCOMPARE(paths(), QStringList(d + "/nowy.pdf"));
        QCOMPARE(spy->last().at(0).toJsonObject().value("choices").toObject(), QJsonObject({ { "enc", "l2" }, { "ro", "false" } }));
        QVERIFY(!QFile::exists(d + "/nowy.pdf"));                             // zapisuje program, nie my
    }
    void saveAsks()
    {
        start({ { "mode", "save" }, { "name", "inny.txt" } });
        click("c.txt");
        QCOMPARE(item("chooserName")->property("text").toString(), QString("c.txt"));
        press("chooserAccept");
        QVERIFY(dialog());
        shot("42-zastapic");
        key(Qt::Key_Return);                                                  // sam Enter nie zastępuje
        QCOMPARE(spy->size(), 0);
        key(Qt::Key_Escape);
        QTRY_VERIFY(!dialog());
        QCOMPARE(spy->size(), 0);
        item("chooserName")->setProperty("text", "Kat");                      // nazwa katalogu: wejście
        press("chooserAccept");
        QTRY_COMPARE(app->folder.path(), d + "/Kat");
        QCOMPARE(spy->size(), 0);
        item("chooserName")->setProperty("text", "nie ma/x.txt");
        press("chooserAccept");
        QCOMPARE(spy->size(), 0);
        item("chooserName")->setProperty("text", "../z.txt");
        press("chooserAccept");
        QCOMPARE(paths(), QStringList(d + "/z.txt"));
    }
    void folders()
    {
        start({ { "mode", "folder" } });
        QCOMPARE(names(), QStringList("Kat"));
        shot("43-katalog");
        press("chooserAccept");                                               // nic nie zaznaczone: ten, w którym jesteśmy
        QCOMPARE(paths(), QStringList(d));
        start({ { "mode", "folder" } });
        click("Kat");
        press("chooserAccept");
        QCOMPARE(paths(), QStringList(d + "/Kat"));
    }
    void saveFiles()
    {
        start({ { "mode", "files" }, { "names", QJsonArray { "c.txt", "c.txt", "../../ucieczka", "nowy", ".." } } });
        press("chooserAccept");
        QCOMPARE(paths(), QStringList({ d + "/c (2).txt", d + "/c (3).txt", d + "/ucieczka", d + "/nowy", d + "/Plik" }));
    }
    void startFolder()
    {
        Chooser c;
        c.setRequest({ { "folder", "/nie/ma" } });
        QCOMPARE(c.startFolder(), d.chopped(QString::number(n).size()) + QString::number(n - 1));     // ostatnio używany (saveFiles)
        c.setRequest({ { "folder", "/usr" } });
        QCOMPARE(c.startFolder(), QString("/usr"));
    }

    void portalRequest()
    {
        QCOMPARE(ChooserPortal::plain("_Otwórz"), QString("Otwórz"));
        QCOMPARE(ChooserPortal::plain("a__b_"), QString("a_b_"));
        const QJsonObject o = ChooserPortal::request("open", "wayland:x", "T", { { "directory", true }, { "multiple", true }, { "current_folder", QByteArray("/usr/share\0", 11) } });
        QCOMPARE(o.value("mode").toString(), QString("folder"));
        QCOMPARE(o.value("folder").toString(), QString("/usr/share"));
        const QJsonObject s = ChooserPortal::request("save", "", "T", { { "current_file", QByteArray("/a/ł.txt\0", 10) } });
        QCOMPARE(s.value("folder").toString(), QString("/a"));
        QCOMPARE(s.value("name").toString(), QString("ł.txt"));
        QCOMPARE(ChooserPortal::request("save", "", "", { { "current_name", "../../x" } }).value("name").toString(), QString("x"));
        const QVariantMap r = ChooserPortal::results("open", { { "paths", QJsonArray { "/a/z #1 ą%.txt" } } }, {});
        QCOMPARE(r.value("uris").toStringList(), QStringList("file:///a/z%20%231%20%C4%85%25.txt"));
    }
};

static int s_warnings = 0;
static QtMessageHandler s_old;

int main(int argc, char **argv)
{
    TestHome h;
    s_old = qInstallMessageHandler([](QtMsgType t, const QMessageLogContext &c, const QString &m) { if (m.contains("qrc:")) ++s_warnings; s_old(t, c, m); });
    QGuiApplication a(argc, argv);
    a.setQuitOnLastWindowClosed(false);
    App::setup();
    TestChooser t;
    const int rc = QTest::qExec(&t, argc, argv);
    if (s_warnings) fprintf(stderr, "ostrzeżenia QML: %d\n", s_warnings);
    return rc ? rc : s_warnings ? 1 : 0;
}
#include "tst_chooser.moc"
