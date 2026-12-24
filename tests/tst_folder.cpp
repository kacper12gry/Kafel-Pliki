#include "home.h"
#include "folderlook.h"
#include "foldermodel.h"
#include "places.h"

#include <QAbstractItemModelTester>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTest>
#include <sys/xattr.h>

class TestFolder : public QObject
{
    Q_OBJECT
    static QStringList names(const FolderModel &m) { QStringList l; for (int i = 0; i < m.count(); ++i) l << m.get(i).value("name").toString(); return l; }
    QString d;
    int n = 0;
private slots:
    void init() { d = QDir::homePath() + "/f" + QString::number(++n); QDir().mkpath(d); }

    void copiesAfterOriginal()
    {
        for (const char *f : { "Notatki (2).txt", "Notatki.txt", "Notatki (10).txt", "Notatki.md", ".x", "Notatnik" }) put(d + "/" + f);
        FolderModel m;
        m.setShowHidden(true);
        m.setPath(d);
        QTRY_COMPARE(names(m).size(), 6);
        const QStringList n = names(m);
        QCOMPARE(n.mid(n.indexOf("Notatki.md")), QStringList({ "Notatki.md", "Notatki.txt", "Notatki (2).txt", "Notatki (10).txt", "Notatnik" }));
    }

    void ownIcons()
    {
        for (const char *f : { "a.PNG", "b.tar.gz", "c", "d.py", "wersja 1.2 kopia", ".profil", "e.docx" }) put(d + "/" + f);
        put(d + "/program"); QFile::setPermissions(d + "/program", QFile::Permissions(0x7055));
        for (const char *k : { "zwykły", "ładny", "obcy" }) QDir().mkpath(d + "/" + QString::fromUtf8(k));
        QCOMPARE(FolderLook::set({ d + "/ładny" }, "music", "red"), QString());
        // zapisane przez kogoś innego: nieznane nazwy nie przechodzą
        QCOMPARE(::setxattr(QFile::encodeName(d + "/obcy").constData(), "user.kafel.folder", "../zly/blue", 11, 0), 0);
        FolderModel m;
        m.setShowHidden(true);
        m.setPath(d);
        QTRY_COMPARE(m.count(), 11);
        const auto look = [&](const char *n) { return m.get(m.indexOf(d + "/" + QString::fromUtf8(n))).value("look").toString(); };
        QCOMPARE(look("a.PNG"), QString("file/image/png"));
        QCOMPARE(look("b.tar.gz"), QString("file/archive/gz"));
        QCOMPARE(look("c"), QString("file//"));
        QCOMPARE(look("d.py"), QString("file/code/py"));
        QCOMPARE(look("e.docx"), QString("file/word/docx"));
        QCOMPARE(look("wersja 1.2 kopia"), QString("file//"));
        QCOMPARE(look(".profil"), QString("file//"));
        QCOMPARE(look("program"), QString("file/program/"));
        QCOMPARE(look("zwykły"), QString("folder//"));
        QCOMPARE(look("ładny"), QString("folder/music/red"));
        QCOMPARE(FolderLook::get(d + "/obcy"), QString());
        QCOMPARE(FolderLook::set({ d + "/ładny", d + "/zwykły" }, "", ""), QString());       // domyślny; bez atrybutu to nie błąd
        QCOMPARE(FolderLook::get(d + "/ładny"), QString());
        QVERIFY(!FolderLook::set({ d + "/nie ma" }, "music", "").isEmpty());
        for (const QString &s : FolderLook::symbols()) QVERIFY2(FolderLook::set({ d + "/zwykły" }, s, "") == "" && FolderLook::parts(d + "/zwykły") == QStringList({ s, "" }), qPrintable(s));
    }

    void sortFilterHidden()
    {
        for (const char *f : { "plik 10", "plik 2", "Żaba", "ala", ".ukryty" }) put(d + "/" + QString::fromUtf8(f), "12");
        put(d + "/duży", QByteArray(100, 'x'));
        QDir().mkpath(d + "/zkatalog");
        FolderModel m;
        QAbstractItemModelTester t(&m);
        m.setPath(d);
        QTRY_COMPARE(names(m), QStringList({ "zkatalog", "ala", "duży", "plik 2", "plik 10", "Żaba" }));
        QCOMPARE(m.hiddenCount(), 1);
        m.sortBy("size", true);
        QCOMPARE(m.get(1).value("name").toString(), QString("duży"));
        m.sortBy("name", false);
        m.selectAll();
        m.setFilter("PLIK");
        QCOMPARE(names(m), QStringList({ "plik 2", "plik 10" }));
        QCOMPARE(m.selectedCount(), 2);                 // niewidoczne nie zostają zaznaczone
        m.setFilter("");
        QCOMPARE(m.selectedCount(), 2);
        m.setShowHidden(true);
        QVERIFY(names(m).contains(".ukryty"));
    }

    void livesWithChanges()
    {
        for (int i = 0; i < 50; ++i) put(d + "/" + QString::number(i));
        FolderModel m;
        QAbstractItemModelTester t(&m);
        m.setPath(d);
        QTRY_COMPARE(m.count(), 50);
        m.select(m.indexOf(d + "/7"));
        QSignalSpy reset(&m, &QAbstractItemModel::modelReset), shown(&m, &FolderModel::revealed);
        m.selectLater({ d + "/nowy" });
        QCOMPARE(m.selected(), QStringList(d + "/7"));
        put(d + "/nowy");
        QFile::remove(d + "/3");
        QTRY_COMPARE(m.selected(), QStringList(d + "/nowy"));
        QTRY_VERIFY(m.indexOf(d + "/3") < 0);
        QCOMPARE(shown.size(), 1);
        QCOMPARE(reset.size(), 0);                      // lista nie skacze
        put(d + "/nowy", QByteArray(5000, 'x'));
        QTRY_COMPARE(m.get(m.indexOf(d + "/nowy")).value("size").toInt(), 5000);
        QSignalSpy gone(&m, &FolderModel::gone);
        QDir(d).removeRecursively();
        QTRY_VERIFY(gone.size() > 0);
        QVERIFY(!m.error().isEmpty());
    }

    void linksAndLoops()
    {
        put(d + "/a/szukany.txt");
        QFile::link(d, d + "/a/petla");
        QFile::link("/nie/ma", d + "/martwy");
        FolderModel m;
        m.setPath(d);
        QTRY_COMPARE(m.count(), 2);
        QVERIFY(m.get(1).value("broken").toBool());
        m.startSearch("SZUK");
        QTRY_COMPARE(names(m), QStringList("szukany.txt"));     // pętla dowiązań nie zawiesza szukania
        QCOMPARE(m.get(0).value("origin").toString(), QString("a"));
        m.startSearch("");
        QTRY_COMPARE(m.count(), 2);
    }

    void selection()
    {
        for (int i = 0; i < 10; ++i) put(d + "/" + QString::number(i));
        FolderModel m;
        m.setPath(d);
        QTRY_COMPARE(m.count(), 10);
        m.selectRange(5, 3, false);
        QCOMPARE(m.selectedCount(), 3);
        m.toggle(4);
        QCOMPARE(m.selected(), QStringList({ d + "/3", d + "/5" }));
        m.keepSelection();
        m.selectBand(0, 0, 0, 1, 4, true);              // kolumna 0, wiersze 0–1 po 4
        QCOMPARE(m.selectedCount(), 4);
        m.selectBand(0, 0, 9, 9, 4, false);
        QCOMPARE(m.selectedCount(), 10);
        QCOMPARE(m.find("7", 0), 7);
    }

    void bigFolder()
    {
        for (int i = 0; i < 20000; ++i) { QFile f(d + QString("/plik %1.txt").arg(i)); QVERIFY(f.open(QIODevice::WriteOnly)); }
        FolderModel m;
        QElapsedTimer t; t.start();
        m.setPath(d);
        QTRY_COMPARE(m.count(), 20000);
        qInfo("20 000 plików: %lld ms", t.elapsed());
        QVERIFY(t.elapsed() < 3000);
        t.restart();
        m.selectAll(); m.setFilter("99"); m.setFilter("");
        qInfo("zaznaczenie i filtr: %lld ms", t.elapsed());
        QVERIFY(t.elapsed() < 1500);
    }

    void placesHelpers()
    {
        const auto l = Places::disks("36 25 8:1 / /run/media/ja/Mój\\040dysk rw - ext4 /dev/sdb1 rw\n1 2 0:3 / /proc rw - proc proc rw\n");
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].toMap().value("path").toString(), QString("/run/media/ja/Mój dysk"));
        QCOMPARE(Places::resolve("~/x", "/"), QDir::homePath() + "/x");
        QCOMPARE(Places::resolve("../b", "/a/c"), QString("/a/b"));
        QCOMPARE(Places::resolve("file:///a%20b", "/"), QString("/a b"));
        Places p;
        const auto c = p.crumbs(QDir::homePath() + "/a/b");
        QCOMPARE(c.size(), 3);
        QCOMPARE(c[2].toMap().value("path").toString(), QDir::homePath() + "/a/b");
        QCOMPARE(p.crumbs("/usr/lib")[1].toMap().value("path").toString(), QString("/usr"));
    }
};

int main(int argc, char **argv) { TestHome h; QCoreApplication a(argc, argv); TestFolder t; return QTest::qExec(&t, argc, argv); }
#include "tst_folder.moc"
