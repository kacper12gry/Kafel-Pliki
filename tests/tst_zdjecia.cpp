// Zdjęcia: nagłówek Exif (obrót bez ponownej kompresji) i prawdziwe okno. KAFEL_PLIKI_SHOTS=/katalog – także zrzuty.
#include "home.h"
#include "exif.h"
#include "look.h"
#include "viewer.h"

#include <QBuffer>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>

static QImage picture(int w, int h, int hue)
{
    QImage im(w, h, QImage::Format_RGB32);
    im.fill(QColor::fromHsv(hue, 150, 200));
    QPainter p(&im);
    p.fillRect(0, 0, w / 4, h / 4, Qt::red);                // lewy górny róg
    p.setPen(Qt::white);
    for (int x = 0; x < w; x += w / 20) p.drawLine(x, 0, w - x, h);
    return im;
}
static QByteArray jpeg(const QImage &im) { QByteArray b; QBuffer f(&b); im.save(&f, "JPG", 92); return b; }
static QImage shown(const QByteArray &data) { QBuffer b; b.setData(data); QImageReader r(&b); r.setAutoTransform(true); return r.read(); }
// Exif małego aparatu: marka i podkatalog z danymi, bez pola obrotu
static QByteArray withExif(const QByteArray &j, bool big, bool orientation)
{
    QByteArray t(big ? "MM" : "II");
    const auto put = [&](uint v, int n) { for (int i = 0; i < n; ++i) t.append(char(v >> (8 * (big ? n - 1 - i : i)))); };
    const auto entry = [&](uint tag, uint type, uint count, uint value) { put(tag, 2); put(type, 2); put(count, 4); if (type == 3) { put(value, 2); put(0, 2); } else put(value, 4); };
    const uint n = orientation ? 4 : 3, sub = 8 + 2 + n * 12 + 4, data = sub + 2 + 3 * 12 + 4;
    put(42, 2); put(8, 4); put(n, 2);
    entry(0x010f, 2, 6, data); entry(0x0110, 2, 9, data + 6);
    if (orientation) entry(0x0112, 3, 1, 6);
    entry(0x8769, 4, 1, sub);
    put(0, 4); put(3, 2);
    entry(0x829a, 5, 1, data + 36); entry(0x8827, 3, 1, 400); entry(0x9003, 2, 20, data + 15);
    put(0, 4);
    t += QByteArray("Kafel\0Aparat 1\0" "2026:07:04 12:30:00\0\0", 36);
    put(1, 4); put(250, 4); put(0, 1);                      // nieparzysta długość
    QByteArray s("\xff\xe1", 2);
    s.append(char((t.size() + 8) >> 8)); s.append(char((t.size() + 8) & 255));
    s += QByteArray("Exif\0\0", 6) + t;
    QByteArray out = j;
    return out.insert(2, s);
}

class TestZdjecia : public QObject
{
    Q_OBJECT
    QString d = QDir::homePath() + "/Obrazy/Wakacje #1 100%";
    std::unique_ptr<Viewer> v;
    QQuickWindow *w = nullptr;
    void key(Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(w, k, m); }
    QQuickItem *item(const char *name) { return w->findChild<QQuickItem *>(name); }
    void shot(const char *name)
    {
        const QString dir = qEnvironmentVariable("KAFEL_PLIKI_SHOTS");
        if (dir.isEmpty()) return;
        QTest::qWait(500);
        QVERIFY(w->grabWindow().save(dir + "/zdjecia-" + name + ".png"));
    }

private slots:
    void initTestCase()
    {
        for (int i = 0; i < 5; ++i) put(d + QStringLiteral("/IMG_%1.jpg").arg(i), jpeg(picture(1600, 1000, i * 60)));
        put(d + "/IMG_0.jpg", withExif(jpeg(picture(3000, 2000, 200)), false, false));
        put(d + "/uszkodzone.jpg", "to nie jest zdjęcie");
        put(d + "/notatka.txt", "x"); QDir().mkpath(d + "/Podkatalog");
    }
    void orientations()
    {
        const QByteArray j = jpeg(picture(64, 40, 100));
        for (int o = 1; o <= 8; ++o) { int x = o; for (int i = 0; i < 4; ++i) x = Exif::turned(x, 1); QCOMPARE(x, o); QCOMPARE(Exif::turned(Exif::turned(o, 1), -1), o); }
        // każda z ośmiu wartości: Qt po obrocie nagłówka widzi to samo, co obrócony obraz
        QByteArray base = j;
        QVERIFY(Exif::turn(&base, 0));
        const qsizetype at = base.indexOf(QByteArray("\x01\x12\0\x03\0\0\0\x01", 8)) + 9;
        for (int o = 1; o <= 8; ++o) {
            QByteArray one = base;
            one[at] = char(o);
            const QImage before = shown(one);
            QVERIFY(Exif::turn(&one, 1));
            QCOMPARE(shown(one), before.transformed(QTransform().rotate(90)).convertToFormat(shown(one).format()));
            QCOMPARE(one.size(), base.size());
        }
    }
    void lossless()
    {
        const QByteArray plain = jpeg(picture(320, 200, 10));
        for (const QByteArray &j : { plain, withExif(plain, false, false), withExif(plain, true, false), withExif(plain, false, true), withExif(plain, true, true) }) {
            QByteArray t = j;
            const QVariantMap was = Exif::read(j);
            const QImage before = shown(j);
            QVERIFY(Exif::turn(&t, 1));
            QCOMPARE(shown(t), before.transformed(QTransform().rotate(90)).convertToFormat(shown(t).format()));
            QVariantMap now = Exif::read(t);
            QCOMPARE(now.value("orientation").toInt(), Exif::turned(was.value("orientation", 1).toInt(), 1));
            for (const char *k : { "camera", "taken", "exposure", "iso" }) QCOMPARE(now.value(k), was.value(k));
            // dane obrazu bajt w bajt
            QCOMPARE(t.mid(t.indexOf("\xff\xdb")), j.mid(j.indexOf("\xff\xdb")));
            QVERIFY(Exif::turn(&t, 3));
            QCOMPARE(shown(t), before);
        }
        const QVariantMap i = Exif::read(withExif(plain, true, true));
        QCOMPARE(i.value("camera").toString(), QStringLiteral("Kafel Aparat 1"));
        QCOMPARE(i.value("exposure").toString(), QStringLiteral("1/250 s"));
        QCOMPARE(i.value("iso").toInt(), 400);
        QCOMPARE(i.value("taken").toDateTime(), QDateTime(QDate(2026, 7, 4), QTime(12, 30)));
    }
    void broken()
    {
        const QByteArray good = withExif(jpeg(picture(64, 40, 100)), true, false);
        for (qsizetype n = 0; n < 400; ++n) { QByteArray cut = good.left(n); Exif::read(cut); Exif::turn(&cut, 1); }
        for (qsizetype i = 2; i < 160; ++i) for (int x : { 0, 1, 0x7f, 0xff }) { QByteArray b = good; b[i] = char(x); Exif::read(b); const QByteArray was = b; if (!Exif::turn(&b, 1)) QCOMPARE(b, was); }
        QByteArray no("nic");
        QVERIFY(!Exif::turn(&no, 1));
        QVERIFY(!Photos::rotateFile(d + "/uszkodzone.jpg", 1).isEmpty());
        QCOMPARE(get(d + "/uszkodzone.jpg"), QByteArray("to nie jest zdjęcie"));
    }
    void window()
    {
        v = std::make_unique<Viewer>(QStringList { d + "/IMG_2.jpg" });
        w = v->window();
        QVERIFY(w);
        QVERIFY(QTest::qWaitForWindowExposed(w));
        w->requestActivate();
        QCOMPARE(v->photos.name(), QStringLiteral("IMG_2.jpg"));
        QTRY_COMPARE(v->photos.count(), 6);                 // bez notatki i podkatalogu
        QCOMPARE(v->photos.index(), 2);
        QTRY_COMPARE(item("photo")->property("status").toInt(), 1);
        QTRY_COMPARE(v->photos.info().value("width").toInt(), 1600);
        shot("1-okno");
        key(Qt::Key_Right); QCOMPARE(v->photos.name(), QStringLiteral("IMG_3.jpg"));
        key(Qt::Key_Home); QCOMPARE(v->photos.index(), 0);
        key(Qt::Key_Left); QCOMPARE(v->photos.index(), 0);
        key(Qt::Key_I);
        QTRY_COMPARE(v->photos.info().value("iso").toInt(), 400);
        shot("2-dane");
        key(Qt::Key_End); QCOMPARE(v->photos.name(), QStringLiteral("uszkodzone.jpg"));
        QTRY_VERIFY(item("stage")->property("failed").toBool());
        shot("3-uszkodzone");
        key(Qt::Key_I);
        const auto click = [&](QQuickItem *i) { QTest::mouseClick(w, Qt::LeftButton, {}, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint()); };
        click(item("more"));
        QVERIFY(item("menu")->isVisible());
        shot("4-menu");
        key(Qt::Key_Escape); QVERIFY(!item("menu")->isVisible());
        click(item("more"));
        auto *list = item("menuList");                      // ostatnia pozycja: „O programie”
        QTest::mouseClick(w, Qt::LeftButton, {}, list->mapToScene(QPointF(60, list->height() - 22)).toPoint());
        QTRY_VERIFY(item("about")->isVisible());
        shot("o-programie");
        key(Qt::Key_Escape); QVERIFY(!item("about")->isVisible() && w->isVisible());
        w->resize(420, 500);
        QTRY_COMPARE(w->contentItem()->width(), 420.0);
        QVERIFY(item("middle")->x() >= 0 && item("middle")->x() + item("middle")->width() <= item("rest")->x());
        shot("5-waskie"); w->resize(1060, 720);
    }
    void zoom()
    {
        key(Qt::Key_Home);
        QQuickItem *s = item("stage");
        QTRY_VERIFY(s->property("ready").toBool() && s->property("known").toBool());
        QCOMPARE(s->property("zoom").toDouble(), 0.0);
        key(Qt::Key_1); QCOMPARE(s->property("percent").toInt(), 100);
        QVERIFY(s->property("zoomed").toBool());
        QTRY_VERIFY(s->property("sharp").toBool());         // dociągnięta pełna rozdzielczość
        const int was = v->photos.index();
        key(Qt::Key_Right); QCOMPARE(v->photos.index(), was);       // powiększone: strzałka przesuwa
        key(Qt::Key_0); QCOMPARE(s->property("zoom").toDouble(), 0.0);
        QWheelEvent e(QPointF(200, 200), w->mapToGlobal(QPointF(200, 200)), {}, QPoint(0, 480), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(w, &e);
        QTRY_VERIFY(s->property("zoom").toDouble() > s->property("fit").toDouble() * 1.5);
        key(Qt::Key_PageDown); QCOMPARE(v->photos.index(), was + 1);
        QCOMPARE(s->property("zoom").toDouble(), 0.0);      // następne znów dopasowane
    }
    void rotateAndSave()
    {
        const QString f = v->photos.path();
        const QByteArray was = get(f);
        const QImage before = shown(was);
        QTRY_VERIFY(v->photos.info().value("turnable").toBool());
        QTRY_VERIFY(item("stage")->property("ready").toBool());
        key(Qt::Key_R);
        QVERIFY(item("saveBar")->isVisible());
        shot("4-obrot");
        QCOMPARE(get(f), was);                              // sam obrót na ekranie nie rusza pliku
        QSignalSpy saved(&v->photos, &Photos::saved);
        key(Qt::Key_S, Qt::ControlModifier);
        QVERIFY(saved.wait(3000));
        QCOMPARE(saved.at(0).at(1).toString(), QString());
        QCOMPARE(shown(get(f)), before.transformed(QTransform().rotate(90)).convertToFormat(before.format()));
        QTRY_COMPARE(item("stage")->property("turns").toInt(), 0);
        QTRY_COMPARE(v->photos.info().value("width").toInt(), 1000);
        QCOMPARE(v->photos.path(), f);
        QVERIFY(!item("saveBar")->isVisible());
        QCOMPARE(QDir(d).entryList(QDir::Files | QDir::Hidden).size(), 7);      // bez plików tymczasowych
    }
    void trashAndUndo()
    {
        const QString f = v->photos.path();
        const int at = v->photos.index();
        QSignalSpy done(&v->ops, &FileOps::finished);
        key(Qt::Key_Delete);
        QVERIFY(done.wait(3000));
        QVERIFY(!QFile::exists(f));
        QTRY_COMPARE(v->photos.count(), 5);
        QCOMPARE(v->photos.index(), at);                    // następne na tym samym miejscu
        QVERIFY(v->photos.path() != f);
        shot("5-kosz");
        QTRY_VERIFY(!v->ops.busy());
        key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(v->photos.path(), f);
        QVERIFY(QFile::exists(f));
        QCOMPARE(v->photos.count(), 6);
    }
    void watched()
    {
        const QString f = v->photos.path();
        put(d + "/AAA nowe.png", [] { QByteArray b; QBuffer o(&b); picture(200, 100, 5).save(&o, "PNG"); return b; }());
        QTRY_COMPARE(v->photos.count(), 7);
        QCOMPARE(v->photos.path(), f);                      // na ekranie zostaje to samo
        QFile::remove(d + "/AAA nowe.png");
        QTRY_COMPARE(v->photos.count(), 6);
        QCOMPARE(v->photos.path(), f);
    }
    void slideshow()
    {
        key(Qt::Key_Space);
        QVERIFY(w->property("playing").toBool());
        QTRY_VERIFY(w->property("full").toBool());
        const int at = v->photos.index();
        QTRY_VERIFY_WITH_TIMEOUT(v->photos.index() == at + 1, 8000);
        QVERIFY(!w->property("controls").toBool());         // bez ruchu myszy samo zdjęcie
        shot("6-pokaz");
        QTest::mouseMove(w, QPoint(300, 260)); QTRY_VERIFY(w->property("controls").toBool());
        key(Qt::Key_Escape);
        QTRY_VERIFY(!w->property("full").toBool());
        QVERIFY(!w->property("playing").toBool());
    }
    void otherFormats()
    {
        const QString o = QDir::homePath() + "/Obrazy/inne";
        const QByteArray frame = QByteArray::fromHex("21f9040014000000" "2c000000000100010000" "0202440100");
        put(o + "/a.gif", QByteArray::fromHex("47494638396101000100800000ff00000000ff") + frame + frame + QByteArray::fromHex("3b"));
        put(o + "/b.gif", QByteArray::fromHex("47494638396101000100800000ff00000000ff") + frame + QByteArray::fromHex("3b"));
        put(o + "/c.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\"><path fill=\"#008000\" d=\"M0 0h24v24H0z\"/></svg>");
        put(o + "/d.png", jpeg(picture(300, 200, 40)));     // JPEG z rozszerzeniem PNG
        QCOMPARE(Photos::describe(o + "/a.gif").value("animated").toBool(), true);
        QCOMPARE(Photos::describe(o + "/b.gif").value("animated").toBool(), false);
        QCOMPARE(Photos::describe(o + "/d.png").value("turnable").toBool(), true);
        QVERIFY(!Photos::describe(o + "/c.svg").value("turnable").toBool());
        v.reset();
        v = std::make_unique<Viewer>(QStringList { o });
        w = v->window();
        QTRY_COMPARE(v->photos.count(), 4);
        for (const char *name : { "a.gif", "b.gif", "c.svg", "d.png" }) {
            QTRY_VERIFY2(item("stage")->property("ready").toBool() && v->photos.info().value("width").toInt() > 0, name);
            QCOMPARE(v->photos.name(), QString::fromLatin1(name));
            QVERIFY(!item("stage")->property("failed").toBool());
            if (v->photos.name() == "c.svg") QVERIFY(item("photo")->property("implicitWidth").toDouble() > 200);      // rysowany ostro, nie rozciągany
            v->photos.setIndex(v->photos.index() + 1);
        }
    }
    void fewFiles()
    {
        v.reset();
        v = std::make_unique<Viewer>(QStringList { d + "/IMG_4.jpg", d + "/IMG_1.jpg" });
        QTRY_COMPARE(v->photos.count(), 2);
        QCOMPARE(v->photos.name(), QStringLiteral("IMG_4.jpg"));
        v.reset();
        v = std::make_unique<Viewer>(QStringList { d + "/Podkatalog" });
        QTest::qWait(300);
        QCOMPARE(v->photos.count(), 0);
        QCOMPARE(v->photos.canDelete(), false);
    }
    void cleanupTestCase() { v.reset(); }
};

int main(int argc, char **argv)
{
    TestHome h;
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=" + h.dir.path().toUtf8() + "/nie-ma");      // nie wstrzymuj prawdziwego wygaszacza
    QGuiApplication a(argc, argv);
    Viewer::setup();
    TestZdjecia t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_zdjecia.moc"
