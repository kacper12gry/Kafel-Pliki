// Pliki z telefonem: miniatury bez pobierania zdjęć i postęp prawdziwego przesyłania. Telefon udaje tst_mtp z Kafla (--serve):
// prawdziwy protokół i prawdziwe montowanie FUSE.
#include "home.h"
#include "fileops.h"
#include "foldermodel.h"
#include "network.h"
#include "thumbs.h"

#include <QBuffer>
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QProcess>
#include <QSignalSpy>
#include <QTest>

class TestPhone : public QObject
{
    Q_OBJECT
    QProcess m_phone;
    QString m_at;

private slots:
    void initTestCase()
    {
        if (!QFile::exists(QStringLiteral(KAFEL_FAKE_PHONE)) || !QFile::exists(QStringLiteral("/dev/fuse"))) QSKIP("brak zbudowanego Kafla obok albo FUSE");
        const QString h = QDir::homePath();
        // zdjęcie leżące na boku (obrót w nagłówku) i nieobrócona miniatura: lewa połowa czerwona, prawa niebieska
        const auto halves = [](int w, int ht) { QImage i(w, ht, QImage::Format_RGB32); i.fill(Qt::blue); for (int y = 0; y < ht; ++y) for (int x = 0; x < w / 2; ++x) i.setPixelColor(x, y, Qt::red); return i; };
        QByteArray jpeg;
        { QBuffer b(&jpeg); QVERIFY(halves(1600, 1200).save(&b, "JPG")); }
        jpeg.insert(2, QByteArray::fromHex("ffe10022" "457869660000" "49492a0008000000" "0100" "120103000100000006000000" "00000000"));    // Exif: Orientation = 6
        put(h + "/zdjecie.jpg", jpeg);
        QVERIFY(halves(160, 120).save(h + "/miniatura.jpg"));
        m_at = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/kafel-mtp/Telefon";
        QVERIFY(QDir().mkpath(m_at));
        m_phone.start(QStringLiteral(KAFEL_FAKE_PHONE), { "--serve", m_at, h + "/zdjecie.jpg", h + "/miniatura.jpg" });
        QVERIFY(m_phone.waitForReadyRead(5000));
        QCOMPARE(m_phone.readAllStandardOutput().trimmed(), QByteArray("gotowe"));
    }
    void cleanupTestCase()
    {
        if (m_phone.state() == QProcess::NotRunning) return;
        m_phone.closeWriteChannel();
        if (!m_phone.waitForFinished(5000)) m_phone.kill();
    }
    void thumbnails()
    {
        QVERIFY(Network::phone(m_at + "/DCIM/film.mp4"));
        const QImage turned = ThumbProvider::fromPhone(m_at + "/DCIM/obrocone.jpg", "image", QSize(256, 256));
        QCOMPARE(turned.size(), QSize(120, 160));
        QVERIFY(turned.pixelColor(60, 20).red() > 200 && turned.pixelColor(60, 140).blue() > 200);
        QCOMPARE(ThumbProvider::fromPhone(m_at + "/DCIM/film.mp4", "video", QSize(80, 80)).size(), QSize(80, 60));
        QVERIFY(ThumbProvider::fromPhone(m_at + "/DCIM/bez.mp4", "video", QSize(80, 80)).isNull());

        ThumbProvider p;
        const auto ask = [&](const QString &name, const char *kind, int box) {
            auto *r = p.requestImageResponse(QString::fromLatin1((m_at + "/DCIM/" + name).toUtf8().toHex()) + "/1/" + kind, QSize(box, box));
            QSignalSpy s(r, &QQuickImageResponse::finished);
            if (!s.count()) s.wait(5000);
            std::unique_ptr<QQuickTextureFactory> t(r->textureFactory());
            const QSize size = t ? t->image().size() : QSize();
            delete r;
            return size;
        };
        QCOMPARE(ask("obrocone.jpg", "image", 256), QSize(120, 160));
        QCOMPARE(ask("obrocone.jpg", "image", 800), QSize(600, 800));       // podgląd: z całego zdjęcia
        QCOMPARE(ask("film.mp4", "video", 256), QSize(160, 120));
        QVERIFY(ask("bez.mp4", "video", 256).isEmpty());

        FolderModel m;
        m.setPath(m_at + "/DCIM");
        QTRY_COMPARE(m.rowCount(), 3);
        for (int i = 0; i < 3; ++i) QVERIFY(m.data(m.index(i), FolderModel::ThumbRole).toString().startsWith("image://thumb/"));
    }
    void uploadProgress()
    {
        const QString film = QDir::homePath() + "/duzy.mkv";
        put(film, QByteArray(20 << 20, 'z'));                               // telefon przyjmuje 256 kB co 20 ms: ok. 1,6 s
        FileOps o;
        QList<double> seen;
        connect(&o, &FileOps::progressChanged, this, [&] { if (o.busy() && o.progress() >= 0) seen << o.progress(); });
        QSignalSpy done(&o, &FileOps::finished);
        o.copy({ film }, m_at);
        QVERIFY(done.wait(15000));
        QCOMPARE(done.at(0).at(2).toStringList(), QStringList());
        QCOMPARE(QFileInfo(m_at + "/duzy.mkv").size(), 20 << 20);
        QVERIFY(std::is_sorted(seen.begin(), seen.end()));
        const auto between = std::count_if(seen.begin(), seen.end(), [](double p) { return p > 0.15 && p < 0.97; });
        QVERIFY2(between >= 4, qPrintable(QStringLiteral("kroków w trakcie przesyłania: %1").arg(between)));
        QVERIFY(seen.last() <= 1.0);
        // puste i małe pliki obok
        put(QDir::homePath() + "/m/pusty", ""); put(QDir::homePath() + "/m/maly", "abc");
        done.clear();
        o.copy({ QDir::homePath() + "/m" }, m_at);
        QVERIFY(done.wait(15000));
        QCOMPARE(done.at(0).at(2).toStringList(), QStringList());
        QCOMPARE(get(m_at + "/m/maly"), QByteArray("abc"));
        QTRY_VERIFY(QFileInfo::exists(m_at + "/m/pusty"));
    }
};

int main(int argc, char **argv) 
{
    TestHome h;
    const QString run = h.dir.path() + "/run";                             // nigdy prawdziwy katalog sesji: widzą go Kafel i Pliki
    QDir().mkpath(run);
    QFile::setPermissions(run, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qputenv("XDG_RUNTIME_DIR", run.toUtf8());
    QGuiApplication a(argc, argv);
    TestPhone t; return QTest::qExec(&t, argc, argv);
}
#include "tst_phone.moc"
