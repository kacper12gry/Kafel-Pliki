#include "home.h"
#include "app.h"

#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>

// Adresy serwerów; z KAFEL_PLIKI_NET=1 (tylko scripts/test-network.sh: prywatna magistrala, prawdziwe kio-fuse) całe okno
class TestNetwork : public QObject
{
    Q_OBJECT
    std::unique_ptr<App> app;
    QQuickWindow *w = nullptr;
    const QString server = "webdav://127.0.0.1:18123";

    QQuickItem *item(const char *name)
    {
        QList<QQuickItem *> todo { w->contentItem() };
        while (!todo.isEmpty()) { QQuickItem *i = todo.takeLast(); if (i->objectName() == QLatin1String(name)) return i; todo << i->childItems(); }
        return nullptr;
    }
    void fill(const char *name, const char *text) { QQuickItem *i = item(name); QVERIFY2(i, name); i->setProperty("text", text); }
    void key(Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(w, k, m); }
    bool dialog() { return qvariant_cast<QObject *>(w->property("dialogs"))->property("open").toBool(); }
    void window()
    {
        app = std::make_unique<App>(QDir::homePath());
        w = app->window();
        w->resize(960, 620);
        w->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(w));
        QTRY_VERIFY(!app->folder.loading());
    }
    void server_(const char *address) { QVERIFY(QMetaObject::invokeMethod(qvariant_cast<QObject *>(w->property("dialogs")), "server", Q_ARG(QVariant, address), Q_ARG(QVariant, ""), Q_ARG(QVariant, ""))); QTest::qWait(50); }
    void shot(const char *name)
    {
        const QString dir = qEnvironmentVariable("KAFEL_PLIKI_SHOTS");
        if (!dir.isEmpty()) { QTest::qWait(300); QVERIFY(w->grabWindow().save(dir + "/" + name + ".png")); }
    }
    QStringList names() const { QStringList l; for (int i = 0; i < app->folder.count(); ++i) l << app->folder.get(i).value("name").toString(); return l; }

private slots:
    void cleanupTestCase() { app.reset(); }
    void address()
    {
        const auto url = [](const char *t) { return Network::parse(QString::fromUtf8(t)).url.toString(); };
        QCOMPARE(url("smb://nas/filmy/"), QString("smb://nas/filmy"));
        QCOMPARE(url("\\\\nas\\filmy\\2026"), QString("smb://nas/filmy/2026"));
        QCOMPARE(url("//nas/filmy"), QString("smb://nas/filmy"));
        QCOMPARE(url("nas/Moje zdjęcia"), QString("smb://nas/Moje zdjęcia"));
        QCOMPARE(url("ssh://jan@serwer:2222/home"), QString("sftp://jan@serwer:2222/home"));
        QCOMPARE(url("https://chmura.pl/dav?x=1#y"), QString("webdavs://chmura.pl/dav"));
        for (const char *bad : { "", "   ", "file:///etc", "smb://", "javascript://x", "smb:///etc" }) QVERIFY2(!Network::parse(bad).error.isEmpty(), bad);
        QVERIFY(Network::isAddress("sftp://x") && Network::isAddress("\\\\nas\\x") && !Network::isAddress("/a/b://c") && !Network::isAddress("file:///x") && !Network::isAddress("kat/plik"));
        QCOMPARE(Network::labelOf(QUrl("smb://nas/a/filmy")), QString("filmy na nas"));
        QCOMPARE(Network::labelOf(QUrl("sftp://nas/")), QString("nas"));
    }
    void live()
    {
        if (qEnvironmentVariableIsEmpty("KAFEL_PLIKI_NET")) QSKIP("scripts/test-network.sh");
        window();
        QVERIFY(app->network.available());
        QSignalSpy opened(&app->network, &Network::opened), failed(&app->network, &Network::failed), lost(&app->network, &Network::passwordNotSaved);
        server_("webdav://127.0.0.1:18123/");
        fill("serverUser", "jan"); fill("serverPassword", "zle");
        shot("50-polacz");
        item("serverPassword")->property("input").value<QQuickItem *>()->forceActiveFocus();
        key(Qt::Key_Return);
        QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 15000);
        QVERIFY(dialog() && app->network.places().isEmpty());                    // nieudane nie trafia na listę
        shot("51-zle-haslo");
        fill("serverPassword", "sekret &?#a");
        key(Qt::Key_Return);
        QTRY_COMPARE_WITH_TIMEOUT(opened.size(), 1, 15000);
        QTRY_VERIFY(!dialog());
        QTRY_COMPARE(names(), QStringList({ "Kat", "a.txt" }));
        const QString root = app->folder.path();
        QVERIFY(Network::remote(root) && !root.contains("sekret"));
        shot("52-udzial");
        QVERIFY(!w->property("canGoUp").toBool());
        QCOMPARE(app->places.crumbs(root + "/Kat").value(0).toMap().value("label").toString(), QString("127.0.0.1"));
        // praca na plikach: tam, z powrotem, bez kosza
        put(QDir::homePath() + "/ź 1.txt", "tresc");
        app->ops.copy({ QDir::homePath() + "/ź 1.txt" }, root + "/Kat");
        QTRY_VERIFY(!app->ops.busy());
        QTRY_COMPARE(get(qEnvironmentVariable("KAFEL_PLIKI_SRV") + "/Kat/ź 1.txt"), QByteArray("tresc"));
        app->ops.move({ root + "/Kat/ź 1.txt" }, QDir::homePath() + "/share");
        QTRY_VERIFY(!app->ops.busy());
        QCOMPARE(get(QDir::homePath() + "/share/ź 1.txt"), QByteArray("tresc"));
        QTRY_VERIFY(!QFile::exists(qEnvironmentVariable("KAFEL_PLIKI_SRV") + "/Kat/ź 1.txt"));
        app->folder.select(app->folder.indexOf(root + "/a.txt"));
        key(Qt::Key_Delete);
        QVERIFY(dialog());                                                       // na serwerze nie ma kosza: pytanie
        key(Qt::Key_Escape);
        QVERIFY(QFile::exists(root + "/a.txt"));
        QVERIFY(app->network.keepFolder(root + "/Kat"));
        QCOMPARE(app->network.places().size(), 2);
        // następne uruchomienie: hasło z portfela, nic w ustawieniach
        QTest::qWait(300);
        QCOMPARE(lost.size(), 0);
        app.reset();
        QByteArray conf;
        for (const QString &f : QDir(QDir::homePath() + "/config/kafel").entryList(QDir::Files)) conf += get(QDir::homePath() + "/config/kafel/" + f);
        QVERIFY(conf.contains("127.0.0.1") && !conf.contains("sekret"));
        window();
        QSignalSpy again(&app->network, &Network::opened);
        const QString id = app->network.places().value(1).toMap().value("id").toString();
        app->network.open(id);
        QTRY_COMPARE_WITH_TIMEOUT(again.size(), 1, 15000);
        QTRY_COMPARE(app->folder.path(), root + "/Kat");
        for (const QVariant &v : app->network.places()) app->network.forget(v.toMap().value("id").toString());
        QVERIFY(app->network.places().isEmpty());
        QTest::qWait(300);
        QSignalSpy no(&app->network, &Network::failed);
        app->network.connectTo("webdav://127.0.0.1:1/", "", "", false);
        QTRY_COMPARE_WITH_TIMEOUT(no.size(), 1, 15000);
        QTRY_VERIFY(dialog());                                                   // okno z wpisanym adresem i opisem
        key(Qt::Key_Escape);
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
    TestNetwork t;
    const int rc = QTest::qExec(&t, argc, argv);
    if (s_warnings) fprintf(stderr, "ostrzeżenia QML: %d\n", s_warnings);
    return rc ? rc : s_warnings ? 1 : 0;
}
#include "tst_network.moc"
