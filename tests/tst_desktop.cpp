#include "home.h"
#include "app.h"

#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>
#include <fcntl.h>
#include <unistd.h>

// Pulpit (kafel-pliki --desktop) z udawanym Kaflem po drugiej stronie rur.
class TestDesktop : public QObject
{
    Q_OBJECT
    QString h = QDir::homePath(), d = h + "/Pulpit";
    App *app = nullptr;
    QQuickWindow *w = nullptr;
    int toDesktop = -1, fromDesktop = -1;

    QObject *view() { return w->findChild<QObject *>("desktopFiles"); }
    QQuickItem *item(const QString &name)
    {
        QQuickItem *i = nullptr;
        QMetaObject::invokeMethod(w->findChild<QQuickItem *>("files"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, i), Q_ARG(int, app->folder.indexOf(d + "/" + name)));
        if (!i) qWarning("brak elementu %s", qPrintable(name));
        return i;
    }
    QPoint cell(const QString &name) { QQuickItem *i = item(name); return i ? i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint() : QPoint(); }
    bool dialog() { return w->property("asking").toBool(); }
    QList<QJsonObject> messages()
    {
        QTest::qWait(30);
        char b[65536];
        const ssize_t n = ::read(fromDesktop, b, sizeof b);
        QList<QJsonObject> out;
        for (const QByteArray &l : QByteArray(b, qMax<ssize_t>(0, n)).split('\n')) if (!l.isEmpty()) out << QJsonDocument::fromJson(l).object();
        return out;
    }
    QJsonObject menu() { for (const QJsonObject &m : messages()) if (m.contains("menu")) return m["menu"].toObject(); return {}; }
    void pick(const QJsonObject &menu, const QString &label)
    {
        for (const auto &v : menu["items"].toArray())
            if (v.toObject()["label"].toString() == label) {
                const QByteArray l = "{\"pick\":" + QByteArray::number(v.toObject()["n"].toInt()) + "}\n";
                QCOMPARE(::write(toDesktop, l.constData(), size_t(l.size())), l.size());
                return;
            }
        QFAIL(qPrintable("brak pozycji " + label));
    }

    int m_out = -1;
    struct Capture { int saved; Capture(int to) { ::fflush(stdout); saved = ::dup(STDOUT_FILENO); ::dup2(to, STDOUT_FILENO); } ~Capture() { ::dup2(saved, STDOUT_FILENO); ::close(saved); } };

private slots:
    void initTestCase()
    {
        put(h + "/config/user-dirs.dirs", "XDG_DESKTOP_DIR=\"$HOME/Pulpit\"\n");
        QCOMPARE(App::desktopDir(), d);
        QVERIFY(QDir(d).exists());
        const QByteArray prog = "#!/bin/sh\necho ok > '" + h.toUtf8() + "/uruchomiony'\n";
        put(h + "/bin/prog", prog); QFile::setPermissions(h + "/bin/prog", QFile::Permissions(0x7700));
        const QByteArray entry = "[Desktop Entry]\nType=Application\nName=Zasoby\nIcon=x\nExec=" + h.toUtf8() + "/bin/prog\n";
        put(h + "/share/applications/zasoby.desktop", entry);
        QVERIFY(QFile::link(h + "/share/applications/zasoby.desktop", d + "/zasoby.desktop"));
        put(d + "/faktura.desktop", QByteArray(entry).replace("Zasoby", "Faktura.pdf"));
        put(d + "/.directory"); put(d + "/a.txt", "a"); put(d + "/b.txt", "b"); put(d + "/Praca/c.txt", "c");

        int in[2], out[2];
        QCOMPARE(::pipe(in), 0); QCOMPARE(::pipe2(out, O_NONBLOCK), 0);
        ::dup2(in[0], STDIN_FILENO); toDesktop = in[1];
        app = new App(d, {}, {}, true);
        w = app->window();
        QVERIFY(w);
        // wyniki testu idą na stdout, więc podmieniamy go tylko na czas pisania do „Kafla”
        fromDesktop = out[0]; m_out = out[1];
        w->resize(800, 420);
        w->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(w));
        QTRY_COMPARE(app->folder.count(), 5);                       // bez ukrytego .directory
        QTest::qWait(50);
    }
    void look()
    {
        QCOMPARE(w->color().alpha(), 0);
        QCOMPARE(item("a.txt")->x(), 0.0);                          // kolumna przy lewej krawędzi, w dół
        QVERIFY(item("b.txt")->x() > 0 || item("b.txt")->y() > item("a.txt")->y());
        QVERIFY(item("zasoby.desktop")->property("asProgram").toBool());
        QVERIFY(!item("faktura.desktop")->property("asProgram").toBool());      // nie podszywa się pod dokument
        const QString dir = qEnvironmentVariable("KAFEL_PLIKI_SHOTS");
        if (!dir.isEmpty()) QVERIFY(w->grabWindow().save(dir + "/pulpit.png"));
    }
    void keys()
    {
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("Praca"));
        QCOMPARE(app->folder.selected(), QStringList(d + "/Praca"));
        QTest::keyClick(w, Qt::Key_Down);
        QCOMPARE(app->folder.selected(), QStringList(app->folder.get(1).value("path").toString()));
        const int per = view()->property("per").toInt();
        QVERIFY(per >= 2 && per < 5);
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("Praca"));
        QTest::keyClick(w, Qt::Key_Right);
        QCOMPARE(app->folder.selected(), QStringList(app->folder.get(per).value("path").toString()));
        QTest::mouseClick(w, Qt::LeftButton, {}, QPoint(780, 200));
        QVERIFY(app->folder.selected().isEmpty());
    }
    void band()                                                     // prostokąt bierze całą pierwszą kolumnę
    {
        const int cw = int(item("Praca")->width()), per = view()->property("per").toInt();
        QTest::mousePress(w, Qt::LeftButton, {}, QPoint(cw * 3 + 20, 5));
        QTest::mouseMove(w, QPoint(cw * 2 + 20, 100)); QTest::mouseMove(w, QPoint(cw / 2, 410));
        QTest::mouseRelease(w, Qt::LeftButton, {}, QPoint(cw / 2, 410));
        QCOMPARE(app->folder.selected().size(), 5);
        QTest::mousePress(w, Qt::LeftButton, {}, QPoint(cw * 3 + 20, 5));
        QTest::mouseMove(w, QPoint(cw * 2 + 20, 100)); QTest::mouseMove(w, QPoint(cw + cw / 2, 410));
        QTest::mouseRelease(w, Qt::LeftButton, {}, QPoint(cw + cw / 2, 410));
        QCOMPARE(app->folder.selected().size(), 5 - per);
        QTest::mouseClick(w, Qt::LeftButton, {}, QPoint(780, 200));
    }
    void launchers()
    {
        const QString ran = h + "/uruchomiony";
        QTest::mouseDClick(w, Qt::LeftButton, {}, cell("zasoby.desktop"));
        QTRY_VERIFY(QFile::exists(ran));
        QVERIFY(!dialog());
        QVERIFY(QFile::remove(ran));
        QTest::mouseDClick(w, Qt::LeftButton, {}, cell("faktura.desktop"));
        QTRY_VERIFY(dialog());                                      // obcy skrót pyta
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!dialog());
        QTest::qWait(200);
        QVERIFY(!QFile::exists(ran));
        app->apps.trustLauncher(d + "/faktura.desktop");
        QVERIFY(app->apps.launcher(d + "/faktura.desktop").value("trusted").toBool());
        QFile f(d + "/faktura.desktop"); QVERIFY(f.open(QIODevice::Append)); f.write("#\n"); f.close();
        QVERIFY(!app->apps.launcher(d + "/faktura.desktop").value("trusted").toBool());     // zmieniona treść – pyta znowu
    }
    void menus()
    {
        Capture c(m_out);
        app->link.start();
        messages();
        QTest::mouseClick(w, Qt::RightButton, {}, QPoint(780, 200));
        QJsonObject m = menu();
        QVERIFY(m["empty"].toBool());
        QCOMPARE(m["x"].toInt(), 780);
        pick(m, "Typ");
        QTRY_COMPARE(app->folder.sortKey(), QString("type"));
        QTest::mouseClick(w, Qt::RightButton, {}, QPoint(780, 200));
        pick(menu(), "Nazwa");
        QTRY_COMPARE(app->folder.sortKey(), QString("name"));
        QTest::mouseClick(w, Qt::RightButton, {}, cell("a.txt"));
        m = menu();
        QVERIFY(!m["empty"].toBool());
        pick(m, "Zmień nazwę");
        QTRY_VERIFY(dialog());
        bool front = false;                                         // pytanie ma wyjść nad okna
        for (const QJsonObject &o : messages()) front = front || o["front"].toBool();
        QVERIFY(front);
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!dialog());
    }
    void trashAndUndo()
    {
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("b.txt"));
        QTest::keyClick(w, Qt::Key_Delete);
        QTRY_VERIFY(!QFile::exists(d + "/b.txt"));
        QTRY_VERIFY(!app->ops.busy());
        QTest::keyClick(w, Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(get(d + "/b.txt"), QByteArray("b"));
        put(d + "/nowy.txt");                                       // plik z zewnątrz pojawia się sam
        QTRY_VERIFY(app->folder.indexOf(d + "/nowy.txt") >= 0);
    }
    void shellGone()
    {
        QSignalSpy closed(&app->link, &DesktopLink::closed);
        ::close(toDesktop);
        QTRY_COMPARE(closed.size(), 1);
        QVERIFY(!app->link.active());
    }
    void cleanupTestCase() { delete app; }
};

int main(int argc, char *argv[])
{
    QTest::failOnWarning(QRegularExpression("TypeError|ReferenceError|Binding loop|Cannot assign|Unable to assign"));
    TestHome home;
    App::setup();
    QGuiApplication app(argc, argv);
    TestDesktop t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_desktop.moc"
