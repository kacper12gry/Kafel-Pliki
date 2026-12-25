#include "home.h"
#include "fileops.h"
#include "folderlook.h"
#include "taskbarprogress.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>
#include <unistd.h>

// Wyłącznie w katalogu tymczasowym (home.h)
class TestFileOps : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir { QDir::homePath() + QStringLiteral("/t-XXXXXX") };
    int m_n = 0;
    QString d;

    static QStringList ls(const QString &p) { return QDir(p).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name); }
    static QStringList wait(FileOps &o, QStringList *results = nullptr)
    {
        QSignalSpy s(&o, &FileOps::finished);
        if (!s.wait(10000)) return { QStringLiteral("nie skończyło się") };
        if (results) *results = s.at(0).at(1).toStringList();
        return s.at(0).at(2).toStringList();
    }

private slots:
    void init() { d = m_dir.filePath(QString::number(++m_n)); QVERIFY(QDir().mkpath(d + "/a")); QVERIFY(QDir().mkpath(d + "/b")); }

    void copyTree()
    {
        put(d + "/a/x/plik ąę.txt", "treść");
        put(d + "/a/x/pod/duzy", QByteArray(5 << 20, 'z'));
        put(d + "/a/x/pusty", "");
        QVERIFY(QFile::link("pod/duzy", d + "/a/x/link"));
        QVERIFY(QFile::link("/nie/ma", d + "/a/x/martwy"));
        ::chmod(qPrintable(d + "/a/x/plik ąę.txt"), 0640);
        const auto when = QFileInfo(d + "/a/x/plik ąę.txt").lastModified();
        FileOps o;
        o.copy({ d + "/a/x" }, d + "/b");
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(get(d + "/b/x/plik ąę.txt"), QByteArray("treść"));
        QCOMPARE(get(d + "/b/x/pod/duzy").size(), 5 << 20);
        QCOMPARE(QFileInfo(d + "/b/x/pusty").size(), 0);
        QCOMPARE(QFileInfo(d + "/b/x/link").readSymLink(), QStringLiteral("pod/duzy"));
        QVERIFY(QFileInfo(d + "/b/x/martwy").isSymLink());
        struct stat st; ::stat(qPrintable(d + "/b/x/plik ąę.txt"), &st);
        QCOMPARE(int(st.st_mode & 0777), 0640);
        QCOMPARE(QFileInfo(d + "/b/x/plik ąę.txt").lastModified(), when);
        QCOMPARE(ls(d + "/b/x").size(), 5);          // żadnych plików tymczasowych
        QCOMPARE(ls(d + "/a/x").size(), 5);
    }

    void taskbarProgress()
    {
        TaskbarProgress bar(nullptr);
        QList<QVariantMap> sent;
        bar.send = [&sent](const QVariantMap &p) { sent << p; };
        const auto shown = [](double v) { return QVariantMap { { QStringLiteral("progress"), v }, { QStringLiteral("progress-visible"), true } }; };
        const QVariantMap hidden { { QStringLiteral("progress-visible"), false } };
        bar.delayMs = 60000;                                   // krótka operacja: nic
        bar.update(true, 0.5);
        bar.update(false, -1);
        QCOMPARE(sent, QList<QVariantMap>());
        bar.delayMs = 0;
        for (double p : { -1.0, 0.1, 0.101, 0.109, 0.25, 1.0 }) bar.update(true, p);
        bar.update(false, -1);
        bar.update(false, -1);
        QCOMPARE(sent, QList<QVariantMap>({ shown(0.1), shown(0.25), shown(1), hidden }));
        // opóźnienie liczy się od początku każdej operacji
        sent.clear();
        bar.delayMs = 60000;
        bar.update(true, 0.5);
        QCOMPARE(sent, QList<QVariantMap>());
    }

    void folderLookTravels()
    {
        put(d + "/a/kat/środek/plik"); QDir().mkpath(d + "/b");
        QCOMPARE(FolderLook::set({ d + "/a/kat" }, "book", "teal"), QString());
        QCOMPARE(FolderLook::set({ d + "/a/kat/środek" }, "", "pink"), QString());
        FileOps o;
        o.copy({ d + "/a/kat" }, d + "/b");
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(FolderLook::get(d + "/b/kat"), QString("book/teal"));
        QCOMPARE(FolderLook::get(d + "/b/kat/środek"), QString("/pink"));
        QCOMPARE(o.rename(d + "/b/kat", "inny"), QString());
        QCOMPARE(FolderLook::get(d + "/b/inny"), QString("book/teal"));
        o.trash({ d + "/b/inny" });
        QCOMPARE(wait(o), QStringList());
        o.undo();
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(FolderLook::get(d + "/b/inny"), QString("book/teal"));
    }

    void copyHere()
    {
        put(d + "/a/p.tar.gz", "1");
        put(d + "/a/.ukryty", "2");
        FileOps o;
        QStringList r;
        o.copy({ d + "/a/p.tar.gz", d + "/a/.ukryty" }, d + "/a");
        QCOMPARE(wait(o, &r), QStringList());
        QCOMPARE(r, QStringList({ d + "/a/p (2).tar.gz", d + "/a/.ukryty (2)" }));
    }

    void conflicts()
    {
        for (const auto &n : { "1", "2", "3" }) { put(d + "/a/" + n, "nowy"); put(d + "/b/" + n, "stary"); }
        FileOps o;
        int asked = 0;
        connect(&o, &FileOps::conflict, &o, [&](const QVariantMap &i) {
            ++asked;
            QVERIFY(i.value("canReplace").toBool());
            const QString n = i.value("name").toString();
            o.answer(n == "1" ? FileOps::Skip : n == "2" ? FileOps::Replace : FileOps::KeepBoth, false);
        });
        o.move({ d + "/a/1", d + "/a/2", d + "/a/3" }, d + "/b");
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(asked, 3);
        QCOMPARE(get(d + "/b/1"), QByteArray("stary"));
        QCOMPARE(get(d + "/a/1"), QByteArray("nowy"));       // pominięty zostaje w źródle
        QCOMPARE(get(d + "/b/2"), QByteArray("nowy"));
        QCOMPARE(get(d + "/b/3"), QByteArray("stary"));
        QCOMPARE(get(d + "/b/3 (2)"), QByteArray("nowy"));
        QCOMPARE(ls(d + "/a"), QStringList("1"));
    }

    void forAllAndMerge()
    {
        for (const auto &n : { "k/1", "k/2", "k/nowy" }) put(d + "/a/" + n, "nowy");
        for (const auto &n : { "k/1", "k/2", "k/inny" }) put(d + "/b/" + n, "stary");
        FileOps o;
        int folders = 0, files = 0;
        connect(&o, &FileOps::conflict, &o, [&](const QVariantMap &i) {
            if (i.value("bothFolders").toBool()) { ++folders; o.answer(FileOps::Replace, false); }
            else { ++files; o.answer(FileOps::Skip, true); }
        });
        o.move({ d + "/a/k" }, d + "/b");
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(folders, 1);
        QCOMPARE(files, 1);
        QCOMPARE(ls(d + "/b/k"), QStringList({ "1", "2", "inny", "nowy" }));
        QCOMPARE(get(d + "/b/k/1"), QByteArray("stary"));
        QCOMPARE(ls(d + "/a/k"), QStringList({ "1", "2" }));  // pominięte nie przepadły
    }

    void fileNeverReplacesFolder()
    {
        put(d + "/a/n", "plik");
        put(d + "/b/n/wazne", "tak");
        FileOps o;
        connect(&o, &FileOps::conflict, &o, [&](const QVariantMap &i) { QVERIFY(!i.value("canReplace").toBool()); o.answer(FileOps::Replace, true); });
        o.copy({ d + "/a/n" }, d + "/b");
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(get(d + "/b/n/wazne"), QByteArray("tak"));
    }

    void intoItself()
    {
        put(d + "/a/x/p", "1");
        QDir().mkpath(d + "/a/x/w");
        FileOps o;
        for (int i = 0; i < 2; ++i) {
            i ? o.move({ d + "/a/x" }, d + "/a/x/w") : o.copy({ d + "/a/x" }, d + "/a/x/w");
            QCOMPARE(wait(o).size(), 1);
        }
        QCOMPARE(get(d + "/a/x/p"), QByteArray("1"));
        QVERIFY(ls(d + "/a/x/w").isEmpty());
    }

    void acrossDisks()
    {
        QTemporaryDir other(QStringLiteral("/dev/shm/kafel-pliki-XXXXXX"));
        struct stat a, b;
        if (!other.isValid() || ::stat(qPrintable(d), &a) || ::stat(qPrintable(other.path()), &b) || a.st_dev == b.st_dev) QSKIP("brak drugiego systemu plików");
        put(d + "/a/x/p", "1");
        put(d + "/a/x/z", "nowy");
        put(other.path() + "/x/z", "stary");
        QVERIFY(QFile::link("p", d + "/a/x/l"));
        FileOps o;
        connect(&o, &FileOps::conflict, &o, [&](const QVariantMap &i) { o.answer(i.value("bothFolders").toBool() ? FileOps::Replace : FileOps::Skip, true); });
        o.move({ d + "/a/x" }, other.path());
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(get(other.path() + "/x/p"), QByteArray("1"));
        QCOMPARE(get(other.path() + "/x/z"), QByteArray("stary"));
        QVERIFY(QFileInfo(other.path() + "/x/l").isSymLink());
        QCOMPARE(ls(d + "/a/x"), QStringList("z"));
        put(d + "/a/sam", "2");
        o.move({ d + "/a/sam" }, other.path());
        QCOMPARE(wait(o), QStringList());
        QVERIFY(!QFile::exists(d + "/a/sam"));
        o.undo();
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(get(d + "/a/sam"), QByteArray("2"));
        QVERIFY(!QFile::exists(other.path() + "/sam"));
    }

    void removeKeepsLinkTargets()
    {
        put(d + "/b/wazne/p", "zostaje");
        put(d + "/a/x/y/z", "1");
        QVERIFY(QFile::link(d + "/b/wazne", d + "/a/x/link"));
        FileOps o;
        o.remove({ d + "/a/x" });
        QCOMPARE(wait(o), QStringList());
        QVERIFY(!QFile::exists(d + "/a/x"));
        QCOMPARE(get(d + "/b/wazne/p"), QByteArray("zostaje"));
        QVERIFY(QFile::link(d + "/b/wazne", d + "/a/sam"));
        o.remove({ d + "/a/sam" });
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(get(d + "/b/wazne/p"), QByteArray("zostaje"));
    }

    void protectedPaths()
    {
        FileOps o;
        for (const QString &p : { QStringLiteral("/"), QDir::homePath(), QDir::homePath() + "/", d + "/a/../../..", QString("wzgledna") }) {
            o.remove({ p });
            QCOMPARE(wait(o).size(), 1);
            o.trash({ p });
            QCOMPARE(wait(o).size(), 1);
        }
        QVERIFY(QFile::exists(d));
    }

    void trashRestoreUndo()
    {
        put(d + "/a/kosz ą.txt", "1");
        FileOps o;
        o.trash({ d + "/a/kosz ą.txt" });
        QCOMPARE(wait(o), QStringList());
        QVERIFY(!QFile::exists(d + "/a/kosz ą.txt"));
        QCOMPARE(ls(FileOps::trashDir() + "/files").size(), 1);
        QCOMPARE(o.undoText(), QStringLiteral("Cofnij wyrzucenie"));
        o.undo();
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(get(d + "/a/kosz ą.txt"), QByteArray("1"));
        QVERIFY(ls(FileOps::trashDir() + "/info").isEmpty());

        o.trash({ d + "/a/kosz ą.txt" });
        QCOMPARE(wait(o), QStringList());
        const QString in = FileOps::trashDir() + "/files/" + ls(FileOps::trashDir() + "/files").value(0);
        put(d + "/a/kosz ą.txt", "zajęte");
        o.restore({ in });
        QCOMPARE(wait(o).size(), 1);                                    // zajęte miejsce: nic nie zastąpione
        QCOMPARE(get(d + "/a/kosz ą.txt"), QByteArray("zajęte"));
        QVERIFY(QFile::remove(d + "/a/kosz ą.txt"));
        o.restore({ in });
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(get(d + "/a/kosz ą.txt"), QByteArray("1"));

        for (const bool away : { false, true }) {                       // usunięte z kosza albo przeniesione z niego: bez śladu
            o.trash({ d + "/a/kosz ą.txt" });
            wait(o);
            const QString t = FileOps::trashDir() + "/files/" + ls(FileOps::trashDir() + "/files").value(0);
            if (away) o.move({ t }, d + "/b"); else o.remove({ t });
            QCOMPARE(wait(o), QStringList());
            QVERIFY(ls(FileOps::trashDir() + "/info").isEmpty());
            put(d + "/a/kosz ą.txt", "1");
        }

        o.trash({ d + "/a/kosz ą.txt" });
        wait(o);
        o.emptyTrash();
        QCOMPARE(wait(o), QStringList());
        QVERIFY(ls(FileOps::trashDir() + "/files").isEmpty() && ls(FileOps::trashDir() + "/info").isEmpty());
    }

    void renameAndCreate()
    {
        put(d + "/a/1", "1"); put(d + "/a/2", "2");
        FileOps o;
        QVERIFY(!o.rename(d + "/a/1", "2").isEmpty());
        QCOMPARE(get(d + "/a/2"), QByteArray("2"));
        QVERIFY(!o.rename(d + "/a/1", "../b/1").isEmpty());
        QCOMPARE(o.rename(d + "/a/1", "Nowa nazwa"), QString());
        o.undo();
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(get(d + "/a/1"), QByteArray("1"));
        QCOMPARE(o.makeFolder(d + "/a", "k"), QString());
        QVERIFY(!o.makeFolder(d + "/a", "k").isEmpty());
        QVERIFY(!o.makeFile(d + "/a", "1").isEmpty());
        QCOMPARE(get(d + "/a/1"), QByteArray("1"));
    }

    void cancelLeavesNoPart()
    {
        for (int i = 0; i < 40; ++i) put(d + "/a/x/" + QString::number(i), QByteArray(3 << 20, char(i)));
        FileOps o;
        QSignalSpy s(&o, &FileOps::finished);
        int part = 0;
        for (int round = 0; round < 10; ++round) {                      // różne chwile: na btrfs kopia całości trwa kilka ms
            const QString to = d + "/b" + QString::number(round);
            QVERIFY(QDir().mkpath(to));
            o.copy({ d + "/a/x" }, to);
            QTest::qSleep(round);
            o.cancel();
            QTRY_COMPARE_WITH_TIMEOUT(s.count(), round + 1, 10000);
            const QStringList got = QDir(to + "/x").exists() ? ls(to + "/x") : QStringList();
            part += !got.isEmpty() && got.size() < 40;
            for (const QString &n : got) QVERIFY2(!n.endsWith(".part") && QFileInfo(to + "/x/" + n).size() == 3 << 20, qPrintable(n));
            QVERIFY(QDir(to).removeRecursively());
        }
        if (!part) qWarning("żadna próba nie trafiła w środek kopiowania");
        QCOMPARE(ls(d + "/a/x").size(), 40);
        o.copy({ d + "/a/x/1" }, d + "/b");                             // po przerwaniu następna operacja działa
        QCOMPARE(wait(o), QStringList());
    }

    // zlecone zaraz po „Przerwij”, gdy przerwana praca jeszcze się kończy (tu: czeka na odpowiedź; na co dzień pendrive dopisuje dane)
    void orderedRightAfterCancel()
    {
        put(d + "/a/1", "nowy"); put(d + "/b/1", "stary"); put(d + "/a/y", "y"); put(d + "/a/z", "z");
        FileOps o;
        QSignalSpy s(&o, &FileOps::finished);
        connect(&o, &FileOps::conflict, &o, [&] { o.cancel(); o.copy({ d + "/a/z" }, d + "/b"); });
        o.copy({ d + "/a/1" }, d + "/b");
        o.copy({ d + "/a/y" }, d + "/b");                               // czekało w kolejce – przerwane razem z pierwszą
        QTRY_COMPARE_WITH_TIMEOUT(s.count(), 3, 10000);
        QCOMPARE(get(d + "/b/1"), QByteArray("stary"));
        QVERIFY(!QFile::exists(d + "/b/y"));
        QCOMPARE(get(d + "/b/z"), QByteArray("z"));
    }

    void cancelledQuestionKeepsQueue()
    {
        put(d + "/a/1", "nowy"); put(d + "/b/1", "stary"); put(d + "/a/2", "2");
        FileOps o;
        QSignalSpy s(&o, &FileOps::finished);
        connect(&o, &FileOps::conflict, &o, [&] { o.answer(FileOps::Cancel, false); });
        o.copy({ d + "/a/1" }, d + "/b");
        o.copy({ d + "/a/2" }, d + "/b");
        QTRY_COMPARE_WITH_TIMEOUT(s.count(), 2, 10000);
        QCOMPARE(get(d + "/b/1"), QByteArray("stary"));
        QCOMPARE(get(d + "/b/2"), QByteArray("2"));
    }

    void trashOnDisks()
    {
        const QString uid = QString::number(getuid()), m1 = d + "/dysk a", m2 = d + "/m2";
        const auto fill = [](const QString &bin, const QByteArray &rec) { put(bin + "/files/plik", "z dysku"); put(bin + "/info/plik.trashinfo", "[Trash Info]\nPath=" + rec + "\nDeletionDate=2026-01-01T10:00:00\n"); };
        fill(m1 + "/.Trash-" + uid, "kat/dawna%20nazwa.txt");
        fill(m2 + "/.Trash/" + uid, "inna.txt");
        put(d + "/m3/.Trash-" + uid + "x/files/obcy"); put(d + "/siec/.Trash-" + uid + "/files/sieciowy");
        QVERIFY(::chmod(QFile::encodeName(m2 + "/.Trash").constData(), 01777) == 0);
        const auto line = [](QString p, const char *src) { return "36 35 8:1 / " + p.replace(" ", "\\040").toUtf8() + " rw,relatime shared:1 - ext4 " + src + " rw\n"; };
        put(QDir::homePath() + "/mountinfo", line(m1, "/dev/sdx1") + line(m1, "/dev/sdx1") + line(m2, "/dev/sdx2") + line(d + "/m3", "/dev/sdx3") + line(d + "/siec", "serwer:/x"));
        QCOMPARE(FileOps::diskTrashDirs(), QStringList({ m1 + "/.Trash-" + uid, m2 + "/.Trash/" + uid }));
        QCOMPARE(FileOps::trashTopOf(m1 + "/.Trash-" + uid + "/files/a/b"), m1 + "/.Trash-" + uid + "/files");
        QCOMPARE(FileOps::trashTopOf(m1 + "/.Trash-" + uid + "9/files/a"), QString());
        FileOps o;
        o.restore({ m1 + "/.Trash-" + uid + "/files/plik", m2 + "/.Trash/" + uid + "/files/plik" });
        QCOMPARE(wait(o), QStringList());
        QCOMPARE(get(m1 + "/kat/dawna nazwa.txt"), QByteArray("z dysku"));
        QCOMPARE(get(m2 + "/inna.txt"), QByteArray("z dysku"));
        fill(m1 + "/.Trash-" + uid, "a"); fill(m2 + "/.Trash/" + uid, "b");
        o.emptyTrash();
        QCOMPARE(wait(o), QStringList());
        QVERIFY(ls(m1 + "/.Trash-" + uid + "/files").isEmpty() && ls(m2 + "/.Trash/" + uid + "/info").isEmpty());
        QVERIFY(QFile::exists(d + "/m3/.Trash-" + uid + "x/files/obcy") && QFile::exists(d + "/siec/.Trash-" + uid + "/files/sieciowy"));
        QCOMPARE(get(m1 + "/kat/dawna nazwa.txt"), QByteArray("z dysku"));                           // reszta dysku nietknięta
        QFile::remove(QDir::homePath() + "/mountinfo");
        QCOMPARE(FileOps::diskTrashDirs(), QStringList());
    }

    void archives()
    {
        for (const char *ext : { "zip", "tar.gz", "tar.zst" }) {
            const QString w = d + "/" + ext, a = w + "/arch ą." + ext;
            put(w + "/src/-rf", "opcja"); put(w + "/src/kat/plik ż.txt", "tresc"); put(w + "/src/.ukryty", "u");
            QDir().mkpath(w + "/cel");
            FileOps o;
            QStringList r;
            if (QString(ext) == "tar.zst" && QStandardPaths::findExecutable("zstd").isEmpty()) {
                o.compress({ w + "/src/kat" }, a);
                const QStringList e = wait(o);
                QVERIFY(e.size() == 1 && e.first().contains("zstd") && !QFile::exists(a));
                continue;
            }
            o.compress({ w + "/src/-rf", w + "/src/kat", w + "/src/.ukryty" }, a);
            QCOMPARE(wait(o, &r), QStringList());
            QCOMPARE(r, QStringList(a));
            for (int i = 0; i < 2; ++i) {                               // drugi raz: obok, nic nie zastąpione
                o.extract({ a }, w + "/cel");
                QCOMPARE(wait(o, &r), QStringList());
                const QString out = w + (i ? "/cel/arch ą (2)" : "/cel/arch ą");
                QCOMPARE(r, QStringList(out));
                QCOMPARE(get(out + "/-rf"), QByteArray("opcja"));
                QCOMPARE(get(out + "/kat/plik ż.txt"), QByteArray("tresc"));
                QCOMPARE(ls(out).size(), 3);
            }
            QCOMPARE(ls(w + "/cel").size(), 2);
            o.compress({ w + "/src/kat" }, a);                          // zajęta nazwa: stare archiwum zostaje
            const QByteArray before = get(a);
            QCOMPARE(wait(o).size(), 1);
            QCOMPARE(get(a), before);
            o.compress({ w + "/src/kat" }, w + "/jeden." + ext);
            QCOMPARE(wait(o), QStringList());
            o.extract({ w + "/jeden." + ext }, w + "/cel");              // jeden katalog w środku – bez dodatkowego poziomu
            QCOMPARE(wait(o), QStringList());
            QCOMPARE(get(w + "/cel/kat/plik ż.txt"), QByteArray("tresc"));
            put(w + "/zly." + ext, "to nie archiwum");
            o.extract({ w + "/zly." + ext }, w + "/cel");
            QCOMPARE(wait(o).size(), 1);
            QCOMPARE(ls(w + "/cel").size(), 3);                         // po błędzie nic nie zostaje
        }
        QVERIFY(!FileOps::archiveError("x.txt").isEmpty() && !FileOps::archiveError(".zip").isEmpty());
    }

    void renameMany()
    {
        const auto paths = [&](const QStringList &l) { QStringList r; for (const QString &n : l) r << d + "/n/" + n; return r; };
        const auto plan = [&](const QStringList &l, const QVariantMap &rule) {
            QStringList r;
            for (const QVariant &v : FileOps::plannedNames(paths(l), rule).value("items").toList()) r << v.toMap().value("name").toString() + (v.toMap().value("error").toString().isEmpty() ? "" : "!");
            return r;
        };
        for (const char *n : { "1.txt", "2.txt", "3.txt", "IMG a.JPG", "IMG b.tar.gz", ".ukryty" }) put(d + "/n/" + n, n);
        QDir().mkpath(d + "/n/v1.IMG");
        QCOMPARE(plan({ "IMG a.JPG", "IMG b.tar.gz", "v1.IMG" }, { { "mode", "replace" }, { "find", "IMG" }, { "with", "Zdjęcie" } }), QStringList({ "Zdjęcie a.JPG", "Zdjęcie b.tar.gz", "v1.Zdjęcie" }));
        QCOMPARE(plan({ "1.txt", "2.txt" }, { { "mode", "number" }, { "base", "Wakacje ## b" }, { "start", 9 } }), QStringList({ "Wakacje 09 b.txt", "Wakacje 10 b.txt" }));
        QCOMPARE(plan({ "1.txt", ".ukryty" }, { { "mode", "number" }, { "base", "x" } }), QStringList({ "x 1.txt", "x 2" }));
        QCOMPARE(plan({ "1.txt", "2.txt" }, { { "mode", "replace" }, { "find", "1" }, { "with", "2" } }), QStringList({ "2.txt!", "2.txt!" }));       // ta sama nazwa
        QCOMPARE(plan({ "1.txt" }, { { "mode", "replace" }, { "find", "1" }, { "with", "3" } }), QStringList({ "3.txt!" }));                          // zajęta
        QCOMPARE(plan({ "1.txt" }, { { "mode", "replace" }, { "find", "1" }, { "with", "" } }), QStringList({ "!" }));                                // pusta
        QCOMPARE(plan({ "1.txt" }, { { "mode", "replace" }, { "find", "1" }, { "with", "../x" } }), QStringList({ "../x.txt!" }));
        FileOps o;
        const auto all = [&] { return get(d + "/n/1.txt") + get(d + "/n/2.txt") + get(d + "/n/3.txt"); };
        QCOMPARE(o.renameMany(paths({ "1.txt", "2.txt", "3.txt" }), { "2.txt", "3.txt", "4.txt" }), QString());          // łańcuch
        QVERIFY(!QFile::exists(d + "/n/1.txt") && get(d + "/n/2.txt") == "1.txt" && get(d + "/n/4.txt") == "3.txt");
        o.undo(); QCOMPARE(wait(o), QStringList());
        QCOMPARE(all(), QByteArray("1.txt2.txt3.txt"));
        QCOMPARE(o.renameMany(paths({ "1.txt", "2.txt", "3.txt" }), { "2.txt", "3.txt", "1.txt" }), QString());          // koło
        QCOMPARE(all(), QByteArray("3.txt1.txt2.txt"));
        QCOMPARE(ls(d + "/n").size(), 7);                                                                                // nic tymczasowego
        o.undo(); QCOMPARE(wait(o), QStringList());
        QCOMPARE(all(), QByteArray("1.txt2.txt3.txt"));
        QVERIFY(!o.renameMany(paths({ "3.txt", "1.txt" }), { "IMG a.JPG", "nowy.txt" }).isEmpty());                       // zajęte: wszystko zostaje
        QCOMPARE(all(), QByteArray("1.txt2.txt3.txt"));
        QCOMPARE(get(d + "/n/IMG a.JPG"), QByteArray("IMG a.JPG"));
        QCOMPARE(ls(d + "/n").size(), 7);
    }

    void archivePasswords()
    {
        if (QStandardPaths::findExecutable("7z").isEmpty()) QSKIP("brak 7z");
        QVERIFY(!FileOps::archiveError("a.tar.gz", "x").isEmpty() && !FileOps::archiveError("a.zip", "zażółć").isEmpty());
        QVERIFY(FileOps::archiveError("a.7z", "zażółć").isEmpty() && FileOps::archiveError("a.7z").isEmpty());
        // podstawiony 7z zapisuje, z czym go wywołano, i uruchamia prawdziwy
        const QByteArray path = qgetenv("PATH");
        put(d + "/bin/7z", "#!/bin/sh\necho \"$*\" >> '" + (d + "/polecenia").toUtf8() + "'\nexec " + QStandardPaths::findExecutable("7z").toUtf8() + " \"$@\"\n");
        QFile::setPermissions(d + "/bin/7z", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("PATH", (d + "/bin:").toUtf8() + path);
        const QString secret[] = { "Tajne haslo-1", "zażółć \"$HOME" };
        put(d + "/src/kat/plik ż.txt", "tresc"); put(d + "/src/-rf", "opcja");
        QDir().mkpath(d + "/cel");
        FileOps o;
        QStringList r, asked, answers;
        connect(&o, &FileOps::passwordNeeded, &o, [&](const QString &name, bool wrong) { asked << name + (wrong ? " zle" : ""); o.givePassword(answers.isEmpty() ? QString() : answers.takeFirst()); });
        for (int i = 0; i < 2; ++i) {
            const QString ext = i ? ".7z" : ".zip", a = d + "/arch" + ext;
            o.compress({ d + "/src/kat", d + "/src/-rf" }, a, secret[i]);
            QCOMPARE(wait(o, &r), QStringList());
            QCOMPARE(r, QStringList(a));
            QVERIFY(!get(a).contains("tresc") && (i == 0 || !get(a).contains("plik")));
            asked.clear();
            answers = { "zle", secret[i] };                             // złe, potem dobre
            o.extract({ a }, d + "/cel");
            QCOMPARE(wait(o, &r), QStringList());
            QCOMPARE(asked, QStringList({ "arch" + ext, "arch" + ext + " zle" }));
            QCOMPARE(r.size(), 1);
            QCOMPARE(get(r.first() + "/kat/plik ż.txt"), QByteArray("tresc"));
            QCOMPARE(get(r.first() + "/-rf"), QByteArray("opcja"));
        }
        const int before = ls(d + "/cel").size();
        answers.clear();                                                // rezygnacja: ani błędu, ani śmieci
        o.extract({ d + "/arch.zip" }, d + "/cel");
        QCOMPARE(wait(o, &r), QStringList());
        QVERIFY(r.isEmpty());
        QCOMPARE(ls(d + "/cel").size(), before);
        QFile::copy(d + "/arch.zip", d + "/drugi.zip");                 // to samo hasło: jedno pytanie
        asked.clear(); answers = { secret[0] };
        o.extract({ d + "/arch.zip", d + "/drugi.zip" }, d + "/cel");
        QCOMPARE(wait(o, &r), QStringList());
        QCOMPARE(asked, QStringList("arch.zip"));
        QCOMPARE(r.size(), 2);
        disconnect(&o, &FileOps::passwordNeeded, nullptr, nullptr);     // „Przerwij” w trakcie pytania
        connect(&o, &FileOps::passwordNeeded, &o, [&] { o.cancel(); });
        const int now = ls(d + "/cel").size();
        o.extract({ d + "/arch.zip" }, d + "/cel");
        wait(o);
        QCOMPARE(ls(d + "/cel").size(), now);
        qputenv("PATH", path);
        const QByteArray cmds = get(d + "/polecenia");
        QVERIFY(cmds.contains("arch.zip"));
        QVERIFY2(!cmds.contains("Tajne") && !cmds.contains("zażółć"), "hasło widać na liście procesów");
    }

    void archiveCannotEscape()
    {
        put(d + "/a/x", "1");
        QProcess p; p.setWorkingDirectory(d + "/a");
        p.start("tar", { "-cPf", d + "/zly.tar", "--transform=s,^x,../../uciekl,", "x" });
        QVERIFY(p.waitForFinished() && p.exitCode() == 0);
        FileOps o;
        o.extract({ d + "/zly.tar" }, d + "/b");
        wait(o);
        QVERIFY(!QFile::exists(d + "/uciekl") && !QFile::exists(m_dir.path() + "/uciekl"));
        QFile::remove(d + "/a/x");
        QVERIFY(QFile::link(d + "/a", d + "/skok"));                    // dowiązanie na zewnątrz, a potem plik „przez” nie
        p.start("sh", { "-c", "cd '" + d + "' && mkdir s && ln -s '" + d + "/a' s/l && tar -cf zly2.tar -C s l && mkdir -p t/l && echo z > t/l/wlamanie && tar -rf zly2.tar -C t l/wlamanie" });
        QVERIFY(p.waitForFinished() && p.exitCode() == 0);
        o.extract({ d + "/zly2.tar" }, d + "/b");
        wait(o);
        QVERIFY(!QFile::exists(d + "/a/wlamanie"));
    }

    void unreadableStays()
    {
        if (::geteuid() == 0) QSKIP("root czyta wszystko");
        QTemporaryDir other(QStringLiteral("/dev/shm/kafel-pliki-XXXXXX"));
        put(d + "/a/x/tajne", "1");
        put(d + "/a/x/jawne", "2");
        ::chmod(qPrintable(d + "/a/x/tajne"), 0);
        FileOps o;
        o.move({ d + "/a/x" }, other.path());
        const QStringList e = wait(o);
        struct stat a, b; ::stat(qPrintable(d), &a); ::stat(qPrintable(other.path()), &b);
        if (a.st_dev == b.st_dev) QSKIP("ten sam system plików");
        QCOMPARE(e.size(), 1);
        QCOMPARE(ls(d + "/a/x"), QStringList("tajne"));
        QCOMPARE(ls(other.path() + "/x"), QStringList("jawne"));
    }
};

int main(int argc, char **argv) { TestHome h; QCoreApplication a(argc, argv); TestFileOps t; return QTest::qExec(&t, argc, argv); }
#include "tst_fileops.moc"
