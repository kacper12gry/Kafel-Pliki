#include "home.h"
#include "app.h"
#include "look.h"
#include "thumbs.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QJSValue>
#include <QPainter>
#include <QPdfWriter>
#include <QStandardPaths>
#include <QProcess>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickItem>
#include <QTest>
#include <QTimer>
#include <unistd.h>

// Prawdziwe okno obsługiwane myszą i klawiaturą. KAFEL_PLIKI_SHOTS=/katalog – zapisuje też zrzuty.
class TestUi : public QObject
{
    Q_OBJECT
    QString h = QDir::homePath(), d = h + "/Dokumenty";
    App *app = nullptr;
    QQuickWindow *w = nullptr;

    void shot(const char *name)
    {
        const QString dir = qEnvironmentVariable("KAFEL_PLIKI_SHOTS");
        if (dir.isEmpty()) return;
        QTest::qWait(500);
        QVERIFY(w->grabWindow().save(dir + "/" + name + ".png"));
    }
    void key(Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(w, k, m); }
    void type(const char *s) { for (; *s; ++s) QTest::keyClick(w, *s); }
    // środek komórki w oknie
    QPoint cell(const QString &name)
    {
        auto *gv = w->findChild<QQuickItem *>("files");
        const int i = app->folder.indexOf(app->folder.path() + "/" + name);
        QQuickItem *item = nullptr;
        QMetaObject::invokeMethod(gv, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, i));
        if (!item) { qWarning("brak elementu %s", qPrintable(name)); return {}; }
        return item->mapToScene(QPointF(app->window()->property("grid").toBool() ? item->width() / 2 : 60, item->height() / 2)).toPoint();
    }
    bool dialog() { return qvariant_cast<QObject *>(w->property("dialogs"))->property("open").toBool(); }
    void open(const QString &p) { QMetaObject::invokeMethod(w, "go", Q_ARG(QVariant, p), Q_ARG(QVariant, QString())); QTRY_VERIFY(!app->folder.loading()); QTest::qWait(30); }

private slots:
    void menuKeys()
    {
        auto *list = w->findChild<QQuickItem *>("files");
        list->forceActiveFocus();
        key(Qt::Key_Home);
        key(Qt::Key_Menu);
        QVERIFY(dialog());
        QTest::qWait(50);
        key(Qt::Key_Down);                                   // pierwsza pozycja: „Otwórz” katalogu
        shot("menu-klawiszami");
        key(Qt::Key_Return);
        QTRY_VERIFY(app->folder.path() != d);
        QVERIFY(!dialog());
        open(d);
        app->folder.clearSelection();
    }
    void about()
    {
        auto *dialogs = qvariant_cast<QObject *>(w->property("dialogs"));
        QMetaObject::invokeMethod(dialogs, "about");
        auto *version = w->findChild<QQuickItem *>("aboutVersion");
        QVERIFY(version && version->isVisible());
        QCOMPARE(version->property("text").toString(), QStringLiteral("Wersja 9.8.7"));
        shot("o-programie");
        key(Qt::Key_Escape);
        QVERIFY(!dialog());
    }
    void initTestCase()
    {
        QStringList warnings;
        put(d + "/Umowa najmu.pdf"); put(d + "/Notatki.txt", "a\n"); put(d + "/Budżet 2026.ods"); put(d + "/skrypt.py"); put(d + "/.ukryty");
        put(d + "/Projekt/plan.md"); QDir().mkpath(d + "/Archiwum");
        QFile::link("Projekt", d + "/Skrót");
        for (int i = 0; i < 4; ++i) {
            QImage im(400, 260 + 60 * i, QImage::Format_RGB32); im.fill(QColor::fromHsv(60 * i + 20, 150, 200));
            QPainter p(&im); p.setBrush(Qt::white); p.drawEllipse(40, 40, 120, 120); p.end();
            im.save(d + QString("/Zdjęcie %1.png").arg(i + 1));
        }
        app = new App(d);
        w = app->window();
        QVERIFY(w);
        w->resize(960, 620);
        w->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(w));
        QTRY_COMPARE(app->folder.count(), 11);
        QTest::qWait(50);
        shot("1-siatka");
    }
    void cleanupTestCase() { delete app; }

    void navigate()
    {
        QTest::mouseDClick(w, Qt::LeftButton, {}, cell("Projekt"));
        QTRY_COMPARE(app->folder.path(), d + "/Projekt");
        QTRY_COMPARE(app->folder.count(), 1);
        key(Qt::Key_Backspace);
        QTRY_COMPARE(app->folder.selected(), QStringList(d + "/Projekt"));       // po wyjściu zaznaczony katalog, z którego się wyszło
        key(Qt::Key_Left, Qt::AltModifier);
        QTRY_COMPARE(app->folder.path(), d + "/Projekt");
        key(Qt::Key_Left, Qt::AltModifier);
        QTRY_COMPARE(app->folder.path(), d);
        key(Qt::Key_L, Qt::ControlModifier);
        type("/usr");
        key(Qt::Key_Return);
        QTRY_COMPARE(app->folder.path(), QString("/usr"));
        open(d);
    }

    void clicksAndKeys()
    {
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("Notatki.txt"));
        QCOMPARE(app->folder.selected(), QStringList(d + "/Notatki.txt"));
        QTest::mouseClick(w, Qt::LeftButton, Qt::ControlModifier, cell("skrypt.py"));
        QCOMPARE(app->folder.selectedCount(), 2);
        key(Qt::Key_Escape);
        QCOMPARE(app->folder.selectedCount(), 0);
        type("um");
        QCOMPARE(app->folder.selected(), QStringList(d + "/Umowa najmu.pdf"));
        key(Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(app->folder.selectedCount(), 11);
        shot("2-zaznaczone");
        key(Qt::Key_Escape);
        key(Qt::Key_H, Qt::ControlModifier);
        QTRY_COMPARE(app->folder.count(), 12);
        key(Qt::Key_H, Qt::ControlModifier);
    }

    void band()
    {
        const QPoint a = cell("Archiwum") - QPoint(58, 60), b = cell("Skrót");
        const QPoint empty(w->width() - 30, w->height() - 60);
        QTest::mousePress(w, Qt::LeftButton, {}, empty);
        for (int i = 1; i <= 5; ++i) QTest::mouseMove(w, empty + (a - empty) * i / 5);
        QCOMPARE(app->folder.selectedCount(), 11);
        QTest::mouseMove(w, empty + QPoint(-20, 0));
        QCOMPARE(app->folder.selectedCount(), 0);
        QTest::mouseRelease(w, Qt::LeftButton, {}, empty);
        Q_UNUSED(b)
    }

    void renameByKeyboard()
    {
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("Notatki.txt"));
        key(Qt::Key_F2);
        QVERIFY(dialog());
        shot("3-zmiana-nazwy");
        type("skrypt");                                 // zaznaczona sama nazwa, .txt zostaje
        key(Qt::Key_Return);
        QTRY_VERIFY(!dialog());
        QCOMPARE(get(d + "/skrypt.txt"), QByteArray("a\n"));
        QTRY_COMPARE(app->folder.selected(), QStringList(d + "/skrypt.txt"));
        key(Qt::Key_F2);
        type("skrypt.py"); key(Qt::Key_Delete); key(Qt::Key_Delete); key(Qt::Key_Delete); key(Qt::Key_Delete);
        key(Qt::Key_Return);
        QVERIFY(dialog());                              // zajęta nazwa: komunikat, plik nietknięty
        QCOMPARE(get(d + "/skrypt.py"), QByteArray("x"));
        key(Qt::Key_Escape);
        QTRY_VERIFY(!dialog());
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(get(d + "/Notatki.txt"), QByteArray("a\n"));
        QTRY_VERIFY(app->folder.indexOf(d + "/Notatki.txt") >= 0);
    }

    void trashAndUndo()
    {
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("skrypt.py"));
        key(Qt::Key_Delete);
        QTRY_VERIFY(!QFile::exists(d + "/skrypt.py"));
        QTRY_VERIFY(!app->ops.undoText().isEmpty());
        shot("4-kosz-cofnij");
        open(Places::trash());
        QCOMPARE(app->folder.count(), 1);
        QCOMPARE(app->folder.get(0).value("name").toString(), QString("skrypt.py"));
        QCOMPARE(app->folder.get(0).value("origin").toString(), d);
        app->folder.selectAll();
        key(Qt::Key_Delete);
        QVERIFY(dialog());
        key(Qt::Key_Return);                            // sam Enter nie usuwa na zawsze
        QTest::qWait(100);
        QVERIFY(dialog());
        QCOMPARE(app->folder.count(), 1);
        key(Qt::Key_Escape);
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(get(d + "/skrypt.py"), QByteArray("x"));
        open(d);
    }

    void copyPasteConflict()
    {
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("Notatki.txt"));
        key(Qt::Key_C, Qt::ControlModifier);
        QVERIFY(QGuiApplication::clipboard()->mimeData()->hasUrls());
        key(Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(get(d + "/Notatki (2).txt"), QByteArray("a\n"));
        QTRY_COMPARE(app->folder.selected(), QStringList(d + "/Notatki (2).txt"));
        put(d + "/Projekt/Notatki.txt", "inne");
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("Notatki.txt"));
        key(Qt::Key_X, Qt::ControlModifier);
        open(d + "/Projekt");
        key(Qt::Key_V, Qt::ControlModifier);
        QTRY_VERIFY(dialog());
        shot("5-zajeta-nazwa");
        QCOMPARE(get(d + "/Projekt/Notatki.txt"), QByteArray("inne"));
        key(Qt::Key_Escape);                            // przerwij: nic się nie zmienia
        QTRY_VERIFY(!app->ops.busy());
        QCOMPARE(get(d + "/Projekt/Notatki.txt"), QByteArray("inne"));
        QCOMPARE(get(d + "/Notatki.txt"), QByteArray("a\n"));
        open(d);
    }

    void contextMenuAndSearch()
    {
        QTest::mouseClick(w, Qt::RightButton, {}, cell("Umowa najmu.pdf"));
        QVERIFY(dialog());
        QCOMPARE(app->folder.selected(), QStringList(d + "/Umowa najmu.pdf"));
        shot("6-menu");
        key(Qt::Key_Escape);
        QVERIFY(!dialog());
        key(Qt::Key_F, Qt::ControlModifier);
        type("plan");
        QTRY_COMPARE(app->folder.count(), 0);
        key(Qt::Key_Return);
        QTRY_COMPARE(app->folder.count(), 1);
        key(Qt::Key_Escape);
        QTRY_VERIFY(app->folder.count() > 5);
    }

    void listDarkAndProperties()
    {
        put(h + "/config/kafel/system.json", "{\"appearance\":{\"scheme\":\"dark\",\"accent\":\"#5c6b20\"}}");
        QTRY_VERIFY(app->engine.singletonInstance<Look *>("Kafel.Ui", "Look")->dark());
        key(Qt::Key_2, Qt::ControlModifier);
        QTest::qWait(50);
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("Umowa najmu.pdf"));
        QCOMPARE(app->folder.selected(), QStringList(d + "/Umowa najmu.pdf"));
        key(Qt::Key_Down);
        QCOMPARE(app->folder.selectedCount(), 1);
        shot("7-lista-ciemna");
        key(Qt::Key_Return, Qt::AltModifier);
        QVERIFY(dialog());
        shot("8-wlasciwosci");
        key(Qt::Key_Escape);
        w->resize(430, 500);
        QTest::qWait(50);
        shot("9-waskie");
        w->resize(960, 620);
    }

    // Upuszczenie z tego samego okna. Samego ruchu myszą Qt „offscreen” nie przenosi – to sprawdza scripts/test-drag.sh w Kaflu.
    void dropOwn(const QStringList &paths, const QString &target)
    {
        QQmlExpression e(app->engine.rootContext(), w, QString("view.dropped({ urls: [%1], source: view, accept: () => {} }, '%2')")
                         .arg("'" + Shell::uriList(paths).replace("\r\n", "','") + "'", target));
        e.evaluate();
        QVERIFY2(!e.hasError(), qPrintable(e.error().toString()));
    }
    void dragAndDrop()
    {
        key(Qt::Key_1, Qt::ControlModifier);
        put(d + "/wlecze 1"); put(d + "/wlecze 2");
        QTRY_VERIFY(app->folder.indexOf(d + "/wlecze 2") >= 0);
        QTest::qWait(50);
        QTest::mouseMove(w, QPoint(500, 580));      // po Ctrl+1 Qt pamięta Ctrl do następnego zdarzenia
        QTest::mouseClick(w, Qt::LeftButton, {}, QPoint(900, 500));
        dropOwn({ d + "/wlecze 1", d + "/wlecze 2" }, d + "/Archiwum");
        QTRY_VERIFY(!QFile::exists(d + "/wlecze 1") && !QFile::exists(d + "/wlecze 2"));                    // ten sam dysk: przeniesienie
        QVERIFY(QFile::exists(d + "/Archiwum/wlecze 1") && QFile::exists(d + "/Archiwum/wlecze 2"));
        dropOwn({ d + "/Archiwum" }, d + "/Archiwum");                                                      // na siebie: nic
        dropOwn({ d + "/Archiwum" }, d);                                                                    // tam, gdzie leży: nic
        QTest::qWait(100);
        QVERIFY(QFile::exists(d + "/Archiwum/wlecze 1") && !QFile::exists(d + "/Archiwum (2)") && !dialog());
        // z innego programu: zawsze kopia
        put(h + "/obcy/plik z zewnątrz");
        QMimeData m; m.setUrls({ QUrl::fromLocalFile(h + "/obcy/plik z zewnątrz") });
        const QPoint at = cell("Archiwum");
        QDragEnterEvent en(at, Qt::CopyAction | Qt::MoveAction, &m, Qt::LeftButton, {}); QCoreApplication::sendEvent(w, &en);
        QDragMoveEvent mv(at, Qt::CopyAction | Qt::MoveAction, &m, Qt::LeftButton, {}); QCoreApplication::sendEvent(w, &mv);
        QDropEvent dr(at, Qt::CopyAction | Qt::MoveAction, &m, Qt::LeftButton, {}); dr.setDropAction(Qt::MoveAction);
        QCoreApplication::sendEvent(w, &dr);
        QCOMPARE(dr.dropAction(), Qt::CopyAction);
        QTRY_VERIFY(QFile::exists(d + "/Archiwum/plik z zewnątrz"));
        QVERIFY(QFile::exists(h + "/obcy/plik z zewnątrz"));
    }

    void touch()
    {
        auto *finger = QTest::createTouchDevice();
        for (int i = 0; i < 80; ++i) put(d + "/Projekt/p" + QString::number(i));
        const QPoint at = cell("Projekt");
        QTest::touchEvent(w, finger).press(0, at, w); QTest::touchEvent(w, finger).release(0, at, w);
        QTRY_COMPARE(app->folder.path(), d + "/Projekt");                       // stuknięcie otwiera
        QTRY_VERIFY(app->folder.count() > 80);
        QTest::qWait(100);
        auto *gv = w->findChild<QQuickItem *>("files");
        const int sel = app->folder.selectedCount();
        QPoint p(500, 500);
        QTest::touchEvent(w, finger).press(0, p, w);
        for (int i = 0; i < 12; ++i) { p.ry() -= 25; QTest::touchEvent(w, finger).move(0, p, w); QTest::qWait(10); }
        QTest::touchEvent(w, finger).release(0, p, w);
        QVERIFY(gv->property("contentY").toReal() > 100);                       // palec przewija, nie zaznacza
        QCOMPARE(app->folder.selectedCount(), sel);
        open(d);
    }

    void tabs()
    {
        QTest::mouseClick(w, Qt::MiddleButton, {}, cell("Projekt"));                                 // w tle
        QCOMPARE(app->folder.path(), d);
        QCOMPARE(w->property("tabs").value<QJSValue>().property("length").toInt(), 2);
        key(Qt::Key_Tab, Qt::ControlModifier);
        QTRY_COMPARE(app->folder.path(), d + "/Projekt");
        QTRY_VERIFY(app->folder.count() > 0);
        key(Qt::Key_T, Qt::ControlModifier);
        open(d + "/Archiwum");
        shot("10-karty");
        key(Qt::Key_Left, Qt::AltModifier);                                                          // historia osobna w każdej karcie
        QTRY_COMPARE(app->folder.path(), d + "/Projekt");
        key(Qt::Key_W, Qt::ControlModifier);
        key(Qt::Key_W, Qt::ControlModifier);
        QTRY_COMPARE(app->folder.path(), d);
        QCOMPARE(w->property("tabs").value<QJSValue>().property("length").toInt(), 1);
        QVERIFY(w->isVisible());
        QTRY_VERIFY(!app->folder.loading());
    }

private:
    // środek komórki w drugim panelu
    QPoint cell2(const QString &name)
    {
        for (QQuickItem *gv : w->findChildren<QQuickItem *>("files")) {
            if (qvariant_cast<QObject *>(gv->property("model")) != &app->second) continue;
            QQuickItem *item = nullptr;
            QMetaObject::invokeMethod(gv, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, app->second.indexOf(app->second.path() + "/" + name)));
            if (item) return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
        }
        qWarning("brak elementu %s", qPrintable(name));
        return {};
    }

private slots:
    void twoPanes()
    {
        const QString a = d + "/Lewy", b = d + "/Prawy";
        put(a + "/jeden.txt", "1"); put(a + "/dwa.txt", "2"); put(a + "/trzy.txt", "3"); put(b + "/stary.txt");
        open(a);
        key(Qt::Key_F3);
        QTRY_COMPARE(app->second.path(), a);                                                         // nowy panel: to samo miejsce, od razu aktywny
        open(b);                                                                                     // więc nawigacja dotyczy jego
        QTRY_COMPARE(app->second.path(), b);
        QCOMPARE(app->folder.path(), a);
        QTRY_COMPARE(app->second.count(), 1);

        key(Qt::Key_Tab);                                                                            // lewy
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("jeden.txt"));
        shot("20-dwa-panele");
        key(Qt::Key_F5, Qt::ShiftModifier);
        QTRY_VERIFY(QFile::exists(b + "/jeden.txt") && QFile::exists(a + "/jeden.txt"));
        QTRY_COMPARE(app->second.selected(), QStringList(b + "/jeden.txt"));                         // widać, co doszło
        QTRY_VERIFY(!app->ops.busy());
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("dwa.txt"));
        key(Qt::Key_F6, Qt::ShiftModifier);
        QTRY_VERIFY(QFile::exists(b + "/dwa.txt") && !QFile::exists(a + "/dwa.txt"));
        QTRY_VERIFY(!app->ops.busy());

        QTRY_VERIFY(app->second.indexOf(b + "/dwa.txt") >= 0);
        QTest::qWait(50);
        QTest::mouseClick(w, Qt::LeftButton, {}, cell2("stary.txt"));                                // kliknięcie uaktywnia panel
        key(Qt::Key_Delete);                                                                         // i tylko w nim działa
        QTRY_VERIFY(!QFile::exists(b + "/stary.txt"));
        QTRY_VERIFY(!app->ops.busy());
        QCOMPARE(app->folder.count(), 2);
        QTRY_COMPARE(app->second.count(), 2);

        key(Qt::Key_F, Qt::ControlModifier);                                                         // szukanie osobne w każdym panelu
        type("jed");
        QCOMPARE(app->second.count(), 1);
        key(Qt::Key_Down);
        key(Qt::Key_Tab);
        QCOMPARE(app->second.filter(), QString("jed"));
        QCOMPARE(app->folder.filter(), QString());
        key(Qt::Key_Tab);
        QCOMPARE(app->second.filter(), QString("jed"));
        key(Qt::Key_Escape);
        QCOMPARE(app->second.count(), 2);

        QDir(b).removeRecursively();                                                                 // znikający katalog w nieaktywnym nie zabiera aktywności
        key(Qt::Key_Tab);
        QTRY_COMPARE(app->second.path(), d);
        key(Qt::Key_Backspace);
        QTRY_COMPARE(app->folder.path(), d);

        key(Qt::Key_1, Qt::ControlModifier);
        w->resize(600, 620);                                                                         // wąskie okno: dwa panele nadal, bez panelu bocznego
        QTest::qWait(100);
        QVERIFY(w->property("both").toBool());
        shot("21-dwa-waskie");
        w->resize(430, 620);
        QTRY_VERIFY(!w->property("both").toBool());
        w->resize(960, 620);
        QTRY_VERIFY(w->property("both").toBool());

        key(Qt::Key_W, Qt::ControlModifier);                                                         // ostatnia karta zamyka panel, nie okno
        QTRY_COMPARE(app->folder.path(), QString());
        QVERIFY(w->isVisible() && !w->property("split").toBool());
        key(Qt::Key_F3);                                                                             // lewy = ten, który został
        QTRY_COMPARE(app->folder.path(), d);
        key(Qt::Key_F3);                                                                             // zostaje aktywny (nowy)
        QTRY_COMPARE(app->second.path(), QString());
        QTRY_VERIFY(!app->folder.loading());
        QCOMPARE(app->folder.path(), d);
        QDir(a).removeRecursively();
        QTRY_COMPARE(app->folder.indexOf(a), -1);
        QTest::qWait(50);
    }

    void trashOfDisk()
    {
        const QString disk = h + "/dysk", bin = disk + "/.Trash-" + QString::number(getuid());
        put(bin + "/files/kat.1/w środku.txt"); put(bin + "/info/kat.1.trashinfo", "[Trash Info]\nPath=Zdj%C4%99cia/kat\nDeletionDate=2026-01-01T10:00:00\n");
        open(Places::trash());
        const int before = app->folder.count();
        put(h + "/mountinfo", "36 35 8:1 / " + disk.toUtf8() + " rw shared:1 - vfat /dev/sdx1 rw\n");
        emit app->places.changed();                                                                  // podłączony dysk
        QTRY_COMPARE(app->folder.count(), before + 1);
        const QVariantMap e = app->folder.get(app->folder.indexOf(bin + "/files/kat.1"));
        QCOMPARE(e.value("name").toString(), QString("kat"));
        open(bin + "/files/kat.1");
        QVERIFY(app->folder.trash() && !app->folder.trashTop());
        QCOMPARE(app->places.crumbs(app->folder.path()).size(), 2);
        shot("22-kosz-dysku");
        key(Qt::Key_Backspace);
        QTRY_COMPARE(app->folder.path(), Places::trash());
        QFile::remove(h + "/mountinfo");
        QDir(disk).removeRecursively();
        open(d);
    }

    void narrowToolbar()
    {
        w->resize(430, 620);
        QTest::qWait(100);
        shot("23-waskie-sciezka");
        key(Qt::Key_F, Qt::ControlModifier);
        type("not");
        QVERIFY(app->folder.filter() == "not");
        shot("24-waskie-szukanie");
        key(Qt::Key_Escape);
        QCOMPARE(app->folder.filter(), QString());
        QVERIFY(!qvariant_cast<QObject *>(w->property("toolbar"))->property("searching").toBool());
        w->resize(960, 620);
        QTest::qWait(50);
    }

    void zoomAndThumbnails()
    {
        QTest::mouseMove(w, QPoint(500, 580));
        for (int i = 0; i < 2; ++i) key(Qt::Key_Plus, Qt::ControlModifier);
        QCOMPARE(w->property("iconSize").toInt(), 128);
        std::atomic_bool stop { false };
        QProcess::execute("ffmpeg", { "-v", "error", "-f", "lavfi", "-i", "testsrc=s=640x360:d=1", d + "/film #1 100%.mp4" });
        if (QFile::exists(d + "/film #1 100%.mp4")) {                                                // krótszy niż 5 s
            const QImage im = ThumbProvider::make(d + "/film #1 100%.mp4", "video", QSize(256, 256), stop);
            QCOMPARE(im.size(), QSize(256, 144));
        }
        if (!QStandardPaths::findExecutable("pdftoppm").isEmpty()) {
            { QPdfWriter pdf(d + "/dok ą.pdf"); QPainter p(&pdf); p.fillRect(0, 0, 4000, 4000, Qt::red); }
            const QImage im = ThumbProvider::make(d + "/dok ą.pdf", "pdf", QSize(256, 256), stop);
            QCOMPARE(im.height(), 256);                                                              // strona A4 w pionie
            QVERIFY(im.width() > 170 && im.width() < 190);
            QFile::remove(d + "/dok ą.pdf");
        }
        QCOMPARE(ThumbProvider::cacheable("/run/media/ja/x.mp4"), false);
        QTest::qWait(1500);
        shot("11-duze-ikony");
        if (QFile::exists(d + "/film #1 100%.mp4")) QVERIFY(QFile::exists(ThumbProvider::cachePath(d + "/film #1 100%.mp4")));
        for (int i = 0; i < 2; ++i) key(Qt::Key_Minus, Qt::ControlModifier);
    }

    void permissions()
    {
        const QString f = d + "/skrypt.py";
        QFile::setPermissions(f, QFile::Permissions(0x6044));
        QCOMPARE(Shell::setExecutable(f, true), QString());
        QCOMPARE(Shell::details(f).value("rights").toString(), QString("rwxr-xr-x"));
        Shell::setAccess(f, 2, 0); Shell::setAccess(f, 1, 1);
        QCOMPARE(Shell::details(f).value("rights").toString(), QString("rwxr-x---"));
        Shell::setExecutable(f, false);
        QCOMPARE(Shell::details(f).value("rights").toString(), QString("rw-r-----"));
        Shell::setAccess(d + "/Archiwum", 2, 1);
        QVERIFY(Shell::details(d + "/Archiwum").value("rights").toString().endsWith("r-x"));
        app->folder.select(app->folder.indexOf(f));
        key(Qt::Key_Return, Qt::AltModifier);
        QVERIFY(dialog());
        shot("12-uprawnienia");
        key(Qt::Key_Escape);
    }

    void archiveFromMenu()
    {
        QQmlExpression e(app->engine.rootContext(), w, "dialogs.compress(['" + d + "/Projekt'])");
        e.evaluate();
        QVERIFY(!e.hasError() && dialog());
        shot("13-spakuj");
        key(Qt::Key_Return);
        QTRY_VERIFY(QFile::exists(d + "/Projekt.zip"));
        QTRY_VERIFY(!dialog() && app->folder.indexOf(d + "/Projekt.zip") >= 0);
        QTest::qWait(100);
        QTest::mouseClick(w, Qt::RightButton, {}, cell("Projekt.zip"));
        QVERIFY(dialog());
        shot("14-menu-archiwum");
        key(Qt::Key_Escape);
    }

    void preview()
    {
        put(d + "/Podgląd/a.txt", QByteArray("pierwszy wiersz ąę\n") + QByteArray(200000, 'x'));
        put(d + "/Podgląd/b.bin", QByteArray("\0\1\2", 3)); QDir().mkpath(d + "/Podgląd/0 kat");
        QFile::copy(d + "/Zdjęcie 1.png", d + "/Podgląd/c.png");
        open(d + "/Podgląd");
        QTRY_COMPARE(app->folder.count(), 4);
        QTest::qWait(100);
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("a.txt"));
        key(Qt::Key_Space);
        QVERIFY(dialog());
        const auto at = [&] { return app->folder.selected().value(0).section('/', -1); };
        QTest::qWait(50);
        QVERIFY(Shell::sample(d + "/Podgląd/a.txt").value("cut").toBool() && !Shell::sample(d + "/Podgląd/b.bin").value("ok").toBool());
        QVERIFY(!Shell::sample("/dev/zero").value("ok").toBool());
        key(Qt::Key_PageDown);
        QVERIFY(w->findChild<QQuickItem *>("previewText")->property("contentY").toReal() > 0);
        key(Qt::Key_PageUp);
        shot("60-podglad-tekst");
        key(Qt::Key_Right); QCOMPARE(at(), QString("b.bin"));
        key(Qt::Key_Right); QCOMPARE(at(), QString("c.png"));
        shot("61-podglad-obraz");
        key(Qt::Key_Right); QCOMPARE(at(), QString("c.png"));                  // koniec listy
        key(Qt::Key_Home); QCOMPARE(at(), QString("c.png"));
        QFile::remove(d + "/Podgląd/c.png");                                    // zniknął w trakcie oglądania
        QTRY_COMPARE(app->folder.count(), 3);
        QTest::qWait(100);
        if (dialog()) key(Qt::Key_Space);
        QTRY_VERIFY(!dialog());
        QTest::mouseClick(w, Qt::LeftButton, {}, cell("0 kat"));
        key(Qt::Key_Space); QVERIFY(dialog());
        shot("62-podglad-katalog");
        key(Qt::Key_Return);                                                    // Enter wchodzi
        QTRY_COMPARE(app->folder.path(), d + "/Podgląd/0 kat");
        QVERIFY(!dialog());
        open(d + "/Podgląd");
        QTRY_COMPARE(app->folder.count(), 3);
        QTest::qWait(100);
        app->folder.selectAll();
        key(Qt::Key_F2);
        QVERIFY(dialog());
        pick("renameNumbers");
        typeText("Lato ##");
        shot("63-wiele-nazw");
        key(Qt::Key_Return);
        QTRY_VERIFY(!dialog() && QFile::exists(d + "/Podgląd/Lato 02.txt") && QFile::exists(d + "/Podgląd/Lato 01"));
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(QFile::exists(d + "/Podgląd/a.txt") && QFile::exists(d + "/Podgląd/0 kat"));
        QTRY_VERIFY(!app->ops.busy());
        open(d);
        QDir(d + "/Podgląd").removeRecursively();
        QTest::qWait(300);
    }

    void typeText(const char *s) { for (; *s; ++s) QTest::keyClick(w, *s); }
    void archivePassword()
    {
        if (QStandardPaths::findExecutable("7z").isEmpty()) QSKIP("brak 7z");
        put(d + "/Sejf/list.txt", "tajne");
        QQmlExpression e(app->engine.rootContext(), w, "dialogs.compress(['" + d + "/Sejf'])");
        e.evaluate();
        QVERIFY(!e.hasError() && dialog());
        QTest::qWait(50);
        pick("archivePassword");
        typeText("abc");
        shot("15-spakuj-haslo");
        key(Qt::Key_Return);
        QTRY_VERIFY(QFile::exists(d + "/Sejf.zip"));
        QTRY_VERIFY(!dialog());
        app->ops.extract({ d + "/Sejf.zip" }, d + "/Archiwum");
        QTRY_VERIFY(dialog());
        QTest::qWait(50);
        typeText("zle"); key(Qt::Key_Return);
        QTest::qWait(400);
        QTRY_VERIFY(dialog());
        shot("16-haslo-archiwum");
        typeText("abc"); key(Qt::Key_Return);
        QTRY_COMPARE(get(d + "/Archiwum/Sejf/list.txt"), QByteArray("tajne"));
        QTRY_VERIFY(!dialog() && !app->ops.busy());
        // inne okno otwarte w chwili pytania: hasło poczeka na swoją kolej
        QQmlExpression p(app->engine.rootContext(), w, "dialogs.create(true)");
        p.evaluate();
        app->ops.extract({ d + "/Sejf.zip" }, d + "/Archiwum");
        QTest::qWait(500);
        key(Qt::Key_Escape);
        QTest::qWait(50);
        QVERIFY(dialog());
        key(Qt::Key_Escape);                                            // rezygnacja
        QTRY_VERIFY(!dialog() && !app->ops.busy());
        QVERIFY(!QFile::exists(d + "/Archiwum/Sejf (2)"));
        QDir(d + "/Sejf").removeRecursively(); QDir(d + "/Archiwum/Sejf").removeRecursively(); QFile::remove(d + "/Sejf.zip");
        QTest::qWait(300);
    }

    // kliknięcie w pole okna „Wygląd katalogu”
    void pick(const char *name)
    {
        QQuickItem *hit = nullptr;
        QList<QQuickItem *> todo { w->contentItem() };
        while (!todo.isEmpty() && !hit) { QQuickItem *i = todo.takeLast(); if (i->objectName() == QLatin1String(name)) hit = i; todo << i->childItems(); }
        QVERIFY2(hit, name);
        QTest::mouseClick(w, Qt::LeftButton, {}, hit->mapToScene(QPointF(hit->width() / 2, hit->height() / 2)).toPoint());
    }
    void folderLook()
    {
        const auto look = [&](const char *n) { return app->folder.get(app->folder.indexOf(d + "/" + QString::fromUtf8(n))).value("look").toString(); };
        const auto ask = [&](const QString &list) {
            QQmlExpression e(app->engine.rootContext(), w, "dialogs.look([" + list + "])");
            e.evaluate();
            QVERIFY2(!e.hasError(), qPrintable(e.error().toString()));
            QVERIFY(dialog());
            QTest::qWait(50);
        };
        const QString one = "'" + d + "/Projekt'", two = one + ",'" + d + "/Archiwum'";
        ask(one);
        pick("tint:orange"); pick("symbol:briefcase");
        shot("30-wyglad-katalogu");
        key(Qt::Key_Return);
        QTRY_VERIFY(!dialog());
        QTRY_COMPARE(look("Projekt"), QString("folder/briefcase/orange"));
        ask(one);                                       // Esc niczego nie zapisuje
        pick("tint:red");
        key(Qt::Key_Escape);
        QTRY_VERIFY(!dialog());
        QCOMPARE(FolderLook::get(d + "/Projekt"), QString("briefcase/orange"));
        ask(two);                                       // kilka naraz
        pick("symbol:"); pick("tint:green");
        key(Qt::Key_Return);
        QTRY_COMPARE(look("Archiwum"), QString("folder//green"));
        QTRY_COMPARE(look("Projekt"), QString("folder//green"));
        shot("31-kolory");
        w->setProperty("ownIcons", false);              // motyw ikon systemu
        shot("32-motyw-systemu");
        w->setProperty("ownIcons", true);
        QCOMPARE(app->shell.pref("ownIcons", "").toString(), QString("true"));
        open(h);                                        // Dokumenty, Pobrane, Obrazy – z symbolami
        QCOMPARE(app->folder.get(app->folder.indexOf(h + "/Pobrane")).value("look").toString(), QString("folder/download/"));
        shot("33-katalog-domowy");
        open(d);
    }

    void folderDisappears()
    {
        QDir().mkpath(d + "/znika/w");
        open(d + "/znika/w");
        QDir(d + "/znika").removeRecursively();
        QTRY_COMPARE(app->folder.path(), d);
    }
};

static int s_warnings = 0;
static QtMessageHandler s_old;

int main(int argc, char **argv)
{
    TestHome h;
    put(h.dir.path() + "/config/user-dirs.dirs", "XDG_DOCUMENTS_DIR=\"$HOME/Dokumenty\"\nXDG_DOWNLOAD_DIR=\"$HOME/Pobrane\"\nXDG_PICTURES_DIR=\"$HOME/Obrazy\"\n");
    for (const char *n : { "Dokumenty", "Pobrane", "Obrazy" }) QDir().mkpath(h.dir.path() + "/" + n);
    s_old = qInstallMessageHandler([](QtMsgType t, const QMessageLogContext &c, const QString &m) {
        if (m.contains("qrc:")) ++s_warnings;           // błędy QML (niezdefiniowane, pętle wiązań) = test nieudany
        s_old(t, c, m);
    });
    QGuiApplication a(argc, argv);
    App::setup();
    QGuiApplication::setApplicationVersion("9.8.7");
    TestUi t;
    const int rc = QTest::qExec(&t, argc, argv);
    if (s_warnings) fprintf(stderr, "Ostrzeżenia QML: %d\n", s_warnings);
    return rc ? rc : s_warnings ? 1 : 0;
}
#include "tst_ui.moc"
