#include "home.h"
#include "app.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVirtualObject>
#include <QGuiApplication>
#include <QProcess>
#include <QSettings>
#include <QTest>

// Panel z nośnikami na atrapie UDisks2 (prywatna magistrala zamiast systemowej – prawdziwe dyski są niewidoczne)
static const QString S = "org.freedesktop.UDisks2.", R = "/org/freedesktop/UDisks2/";

class FakeUdisks : public QDBusVirtualObject
{
public:
    QStringList log;
    QString base;           // „/run/media/…” atrapy
    bool busy = false, unlocked = false, there = true;
    QHash<QString, QString> mounts;

    QString introspect(const QString &) const override { return {}; }
    static QVariant obj(const QString &p) { return QVariant::fromValue(QDBusObjectPath(p)); }
    DiskObjects objects() const
    {
        DiskObjects o;
        const auto fs = [this](const QString &id) { QByteArrayList l; if (mounts.contains(id)) l << mounts[id].toUtf8() + '\0'; return QVariantMap { { "MountPoints", QVariant::fromValue(l) } }; };
        const auto block = [](const QString &drv, const QString &label, const QString &backing = "/") {
            return QVariantMap { { "Drive", obj(drv) }, { "IdLabel", label }, { "Size", 32000000000ull }, { "CryptoBackingDevice", obj(backing) } }; };
        const auto drive = [](const QString &model) { return QVariantMap { { "Model", model }, { "MediaRemovable", true }, { "CanPowerOff", true } }; };
        if (there) {
            o[QDBusObjectPath(R + "drives/k")][S + "Drive"] = drive("Kingston");
            auto &b = o[QDBusObjectPath(R + "block_devices/sda1")];
            b[S + "Block"] = block(R + "drives/k", "Zdjęcia"); b[S + "Filesystem"] = fs("sda1");
        }
        o[QDBusObjectPath(R + "drives/t")][S + "Drive"] = drive("Tajny");
        auto &c = o[QDBusObjectPath(R + "block_devices/sdb1")];
        c[S + "Block"] = block(R + "drives/t", "Sejf");
        c[S + "Encrypted"] = { { "CleartextDevice", obj(unlocked ? R + "block_devices/dm_2d0" : "/") } };
        o[QDBusObjectPath(R + "drives/n")][S + "Drive"] = QVariantMap { { "Model", "WD" } };        // dysk wbudowany: partycja systemu i Windows
        for (const char *id : { "nvme0n1p3", "nvme0n1p4" }) {
            auto &n = o[QDBusObjectPath(R + "block_devices/" + id)];
            n[S + "Block"] = block(R + "drives/n", id[8] == '3' ? "fedora" : "Windows"); n[S + "Block"]["HintSystem"] = true;
            n[S + "Filesystem"] = id[8] == '3' ? QVariantMap { { "MountPoints", QVariant::fromValue(QByteArrayList { QByteArray("/\0", 2) }) } } : fs(id);
            n[S + "Partition"] = QVariantMap { { "Type", "" } };
        }
        if (unlocked) { auto &d = o[QDBusObjectPath(R + "block_devices/dm_2d0")]; d[S + "Block"] = block("/", "Sejf", R + "block_devices/sdb1"); d[S + "Filesystem"] = fs("dm_2d0"); }
        return o;
    }
    bool handleMessage(const QDBusMessage &m, const QDBusConnection &c) override
    {
        const QString id = m.path().section('/', -1), what = m.member();
        if (what == "GetManagedObjects") return c.send(m.createReply(QVariant::fromValue(objects())));
        log << what + " " + id;
        if (what == "Mount") { mounts[id] = base + (id == "sda1" ? "/Zdjęcia" : id == "nvme0n1p4" ? "/Windows" : "/Sejf"); put(mounts[id] + "/plik.txt"); return c.send(m.createReply(mounts[id])); }
        if (what == "Unmount") {
            if (busy) return c.send(m.createErrorReply("org.freedesktop.UDisks2.Error.DeviceBusy", "target is busy"));
            QDir(mounts.take(id)).removeRecursively();
            return c.send(m.createReply());
        }
        if (what == "Unlock") {
            if (m.arguments().value(0).toString() != "tajne") return c.send(m.createErrorReply("org.freedesktop.UDisks2.Error.Failed", "No key available with this passphrase."));
            unlocked = true;
            return c.send(m.createReply(QVariant::fromValue(QDBusObjectPath(R + "block_devices/dm_2d0"))));
        }
        if (what == "PowerOff" && id == "k") there = false;
        return c.send(m.createReply());
    }
};

class TestDiskUi : public QObject
{
    Q_OBJECT
    App *app = nullptr;
    QQuickWindow *w = nullptr;
    FakeUdisks fake;
    QString h = QDir::homePath();

    // pozycje w panelu: pierwszy nośnik pod „System plików”, następny niżej
    void click(int row, bool eject = false) { QTest::mouseClick(w, Qt::LeftButton, {}, QPoint(eject ? 200 : 90, 211 + 38 * (row + int(app->places.items().size()) - 3))); }     // „/mnt” bywa zamontowane
    bool dialog() { return qvariant_cast<QObject *>(w->property("dialogs"))->property("open").toBool(); }
    void type(const char *s) { for (; *s; ++s) QTest::keyClick(w, *s); }
    void shot(const char *n) { const QString o = qEnvironmentVariable("KAFEL_PLIKI_SHOTS"); if (!o.isEmpty()) { QTest::qWait(400); w->grabWindow().save(o + "/" + n + ".png"); } }

private slots:
    void initTestCase()
    {
        qDBusRegisterMetaType<QByteArrayList>();
        fake.base = h + "/media";
        QDBusConnection c = QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"), "atrapa");
        QVERIFY(c.isConnected() && c.registerService("org.freedesktop.UDisks2") && c.registerVirtualObject("/org/freedesktop/UDisks2", &fake, QDBusConnection::SubPath));
        { QSettings s; s.setValue("split", true); s.setValue("splitPath", h + "/config"); }         // poprzednio były dwa panele
        app = new App(h);
        w = app->window();
        QVERIFY(w);
        QTRY_COMPARE(app->second.path(), h + "/config");
        QCOMPARE(app->folder.path(), h);
        w->resize(960, 620);
        w->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(w));
        QTest::keyClick(w, Qt::Key_F3);                                      // dalej jeden, aktywny pierwszy
        QCOMPARE(app->second.path(), QString());
        QTRY_COMPARE(app->disks.drives().size(), 2);
        QVERIFY(!fake.log.join(" ").contains("Mount"));                      // samo nic się nie montuje
        shot("15-dyski");
    }
    void cleanupTestCase() { delete app; }

    void mountOnClick()
    {
        click(0);
        QTRY_COMPARE(app->folder.path(), h + "/media/Zdjęcia");
        QTRY_COMPARE(app->folder.count(), 1);
    }
    void builtIn()                                                           // sama partycja: odmontowanie bez wysuwania dysku
    {
        QCOMPARE(app->disks.internal().size(), 1);
        fake.log.clear();
        click(2);
        QTRY_COMPARE(app->folder.path(), h + "/media/Windows");
        QTest::qWait(400);
        click(2, true);
        QTRY_COMPARE(fake.log, QStringList({ "Mount nvme0n1p4", "Unmount nvme0n1p4" }));
        QTRY_COMPARE(app->folder.path(), h);
        QVERIFY(!dialog());
        click(0);
        QTRY_COMPARE(app->folder.path(), h + "/media/Zdjęcia");
    }
    void busyThenEject()
    {
        fake.busy = true;
        click(0, true);
        QTRY_VERIFY(dialog());                                               // „korzysta z niego…”
        QVERIFY(QFile::exists(h + "/media/Zdjęcia/plik.txt"));
        QCOMPARE(app->folder.path(), h);                                     // sami już z niego wyszliśmy
        shot("16-zajety");
        QTest::keyClick(w, Qt::Key_Escape);
        fake.busy = false;
        fake.log.clear();
        click(0, true);
        QTRY_COMPARE(fake.log, QStringList({ "Unmount sda1", "PowerOff k" }));
        QTRY_COMPARE(app->disks.drives().size(), 1);
        QVERIFY(!dialog());
        shot("17-wysuniety");
    }
    void encrypted()
    {
        click(0);
        QVERIFY(dialog());
        type("zle");
        QTest::keyClick(w, Qt::Key_Return);
        QTest::qWait(300);
        QVERIFY(dialog());
        shot("18-haslo");
        type("tajne");                                                       // złe hasło jest zaznaczone – pisanie je zastępuje
        QTest::keyClick(w, Qt::Key_Return);
        QTRY_VERIFY(!dialog());
        QTRY_COMPARE(app->folder.path(), h + "/media/Sejf");
        QTRY_COMPARE(app->disks.drives().size(), 1);
        fake.log.clear();
        QTest::qWait(400);
        click(0, true);
        QTRY_COMPARE(fake.log, QStringList({ "Unmount dm_2d0", "Lock sdb1", "PowerOff t" }));
    }
};

static int s_warnings = 0;
int main(int argc, char **argv)
{
    TestHome h;
    QProcess bus;
    bus.start("dbus-daemon", { "--session", "--nofork", "--print-address" });
    if (!bus.waitForStarted() || !bus.waitForReadyRead(5000)) { puts("POMINIĘTO: brak dbus-daemon"); return 0; }
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", bus.readLine().trimmed());
    static QtMessageHandler old = qInstallMessageHandler([](QtMsgType t, const QMessageLogContext &c, const QString &m) { if (m.contains("qrc:")) ++s_warnings; old(t, c, m); });
    QGuiApplication a(argc, argv);
    App::setup();
    int rc;
    { TestDiskUi t; rc = QTest::qExec(&t, argc, argv); }
    bus.kill(); bus.waitForFinished();
    return rc ? rc : s_warnings ? 1 : 0;
}
#include "tst_diskui.moc"
