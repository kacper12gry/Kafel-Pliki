// Edytor tekstu: kodowania i końce wierszy bez strat, szkice po awarii i prawdziwe okno. KAFEL_PLIKI_SHOTS=/katalog – także zrzuty.
#include "home.h"
#include "editorapp.h"
#include "highlighter.h"

#include <QClipboard>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QMimeData>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>
#include <QTextBlock>
#include <QTextLayout>
#include <unistd.h>

class TestEdytor : public QObject
{
    Q_OBJECT
    QString d = QDir::homePath() + "/Teksty #1 100%";
    QString state = QDir::homePath() + "/state/kafel/edytor";
    std::unique_ptr<EditorApp> v;
    QQuickWindow *w = nullptr;
    void start(const QStringList &paths)
    {
        v.reset();
        v = std::make_unique<EditorApp>(paths);
        w = v->window();
        QVERIFY(w);
        w->requestActivate();
        QVERIFY(QTest::qWaitForWindowExposed(w));
    }
    void key(Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(w, k, m); }
    void type(const QString &s) { for (const QChar c : s) QTest::keyClick(w, c.toLatin1()); }
    QQuickItem *item(const char *name) { return w->findChild<QQuickItem *>(name); }
    QQuickItem *edit() { return qvariant_cast<QQuickItem *>(qvariant_cast<QQuickItem *>(w->property("view"))->property("edit")); }
    Document *doc() { return v->editor.at(w->property("current").toInt()); }
    bool asking() { return item("ask")->isVisible(); }
    void answer(const char *id) { QMetaObject::invokeMethod(item("ask"), "answer", Q_ARG(QVariant, QString::fromLatin1(id))); }
    void act(const char *id) { QMetaObject::invokeMethod(w, "act", Q_ARG(QVariant, QString::fromLatin1(id))); }
    void shot(const char *name)
    {
        const QString dir = qEnvironmentVariable("KAFEL_PLIKI_SHOTS");
        if (dir.isEmpty()) return;
        QTest::qWait(400);
        QVERIFY(w->grabWindow().save(dir + "/edytor-" + name + ".png"));
    }
    QStringList drafts()
    {
        QStringList out;
        for (const QString &n : QDir(state).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) for (const QString &f : QDir(state + "/" + n).entryList({ "*.json" })) out << state + "/" + n + "/" + f;
        return out;
    }

private slots:
    void init() { QTest::failOnWarning(QRegularExpression("Binding loop|TypeError|ReferenceError")); }
    void initTestCase() { qputenv("XDG_STATE_HOME", (QDir::homePath() + "/state").toUtf8()); }

    void encodings()
    {
        const QString pl = QStringLiteral("Zażółć gęślą jaźń ŻÓŁĆ\nąśź ĄŚŹ\n");
        for (const QString &e : TextFile::encodings()) for (bool crlf : { false, true }) {
            const TextFile::Look look { e, e.startsWith("UTF-16"), crlf };
            const QByteArray b = TextFile::encode(pl, look);
            const TextFile::Loaded l = TextFile::decode(b);
            QVERIFY2(l.error.isEmpty() && l.exact, qPrintable(e));
            QCOMPARE(l.text, pl);
            QVERIFY(l.look == look);
        }
        // każdy bajt wraca taki sam, także nieprzypisany
        QByteArray all;
        for (int i = 1; i < 256; ++i) if (i != '\r' && i != '\n') all.append(char(i));
        for (const char *e : { "Windows-1250", "ISO-8859-2" }) { const auto l = TextFile::decode(all, e); QCOMPARE(l.look.encoding, QString::fromLatin1(e)); QVERIFY(l.exact); }
        QString strange;
        QVERIFY(TextFile::encode(QStringLiteral("a€😀"), { "Windows-1250", false, false }, &strange).isEmpty());
        QCOMPARE(strange, QStringLiteral("😀"));
        QVERIFY(TextFile::decode("\xef\xbb\xbfx\n").look.bom && TextFile::decode("\xef\xbb\xbfx\n").exact);
        QVERIFY(!TextFile::decode("a\r\nb\nc\r\n").exact);
        QVERIFY(!TextFile::decode(QByteArray("ab\0c", 4)).error.isEmpty());
        QVERIFY(!TextFile::decode("\xb1\xe6", "UTF-8").error.isEmpty());
        QCOMPARE(TextFile::decode("").text, QString());
    }

    void fileSafety()
    {
        put(d + "/skrypt.sh", "#!/bin/sh\n");
        QFile::setPermissions(d + "/skrypt.sh", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QFile::link("skrypt.sh", d + "/link.sh");
        QCOMPARE(TextFile::save(d + "/link.sh", "nowy\n"), QString());
        QVERIFY(QFileInfo(d + "/link.sh").isSymLink());
        QCOMPARE(get(d + "/skrypt.sh"), QByteArray("nowy\n"));
        QVERIFY(QFileInfo(d + "/skrypt.sh").isExecutable());
        QFile big(d + "/duzy.txt");
        QVERIFY(big.open(QIODevice::WriteOnly) && big.resize(TextFile::Limit + 1));
        QVERIFY(TextFile::load(d + "/duzy.txt").error.contains("8 MB"));
        QVERIFY(!TextFile::load(d).error.isEmpty());
        QVERIFY(!TextFile::load("/dev/zero").error.isEmpty());
    }

    void writing()
    {
        // twarda spacja, tabulator i brak końca wiersza na końcu pliku zostają
        const QByteArray was = "if a:\r\n    b\xc2\xa0\tc";
        put(d + "/a.py", was);
        start({ d + "/a.py" });
        QCOMPARE(v->editor.count(), 1);
        QCOMPARE(doc()->text().toUtf8(), QByteArray(was).replace("\r\n", "\n"));
        QVERIFY(!doc()->modified() && doc()->crlf());
        QTRY_VERIFY(edit()->hasActiveFocus());
        key(Qt::Key_End, Qt::ControlModifier); key(Qt::Key_Return); type("d"); key(Qt::Key_Tab); type("e");
        QVERIFY(doc()->modified());
        QCOMPARE(w->title(), QStringLiteral("• a.py"));
        key(Qt::Key_S, Qt::ControlModifier);
        QCOMPARE(get(d + "/a.py"), was + "\r\n    d   e");
        QVERIFY(!doc()->modified());
        for (int i = 0; i < 10; ++i) key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(doc()->text().toUtf8(), QByteArray(was).replace("\r\n", "\n"));
        QVERIFY(doc()->modified());                          // cofnięte poza stan zapisany
        // wklejony HTML to sam tekst
        auto *m = new QMimeData; m->setHtml("<b>gruby</b>"); m->setText("gruby");
        QGuiApplication::clipboard()->setMimeData(m);
        key(Qt::Key_A, Qt::ControlModifier); act("paste");
        QCOMPARE(doc()->text(), QStringLiteral("gruby"));
        // wcięcie zaznaczonych wierszy i z powrotem, każde jednym cofnięciem
        key(Qt::Key_A, Qt::ControlModifier); QGuiApplication::clipboard()->setText("x\n  y\n\nz"); act("paste");
        key(Qt::Key_A, Qt::ControlModifier); key(Qt::Key_Tab);
        QCOMPARE(doc()->text(), QStringLiteral("    x\n      y\n\n    z"));
        key(Qt::Key_Backtab, Qt::ShiftModifier); key(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(doc()->text(), QStringLiteral("x\ny\n\nz"));
        key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(doc()->text(), QStringLiteral("x\n  y\n\nz"));
    }

    void searching()
    {
        put(d + "/s.txt", "Łódka łódka ŁÓDKA\naaa\nłódka\n");
        start({ d + "/s.txt" });
        QTRY_VERIFY(edit()->hasActiveFocus());
        key(Qt::Key_F, Qt::ControlModifier);
        item("what")->setProperty("text", QStringLiteral("łódka"));
        QCOMPARE(item("search")->property("found").toInt(), 4);
        QCOMPARE(edit()->property("selectionStart").toInt(), 0);
        key(Qt::Key_Return); QCOMPARE(edit()->property("selectionStart").toInt(), 6);
        key(Qt::Key_Return, Qt::ShiftModifier); QCOMPARE(edit()->property("selectionStart").toInt(), 0);
        key(Qt::Key_Return, Qt::ShiftModifier); QCOMPARE(edit()->property("selectionStart").toInt(), 22);      // od końca
        item("search")->setProperty("matchCase", true);
        QCOMPARE(item("search")->property("found").toInt(), 2);
        key(Qt::Key_H, Qt::ControlModifier);
        item("by")->setProperty("text", QStringLiteral("łódka!"));
        shot("2-szukanie");
        QMetaObject::invokeMethod(item("search"), "replaceAll");
        QCOMPARE(doc()->text(), QStringLiteral("Łódka łódka! ŁÓDKA\naaa\nłódka!\n"));
        key(Qt::Key_Escape); QVERIFY(!item("search")->isVisible());
        QTRY_VERIFY(edit()->hasActiveFocus());
        key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(doc()->text(), QStringLiteral("Łódka łódka ŁÓDKA\naaa\nłódka\n"));
        key(Qt::Key_G, Qt::ControlModifier); type("3"); key(Qt::Key_Return);
        QCOMPARE(doc()->place(edit()->property("cursorPosition").toInt()).value("line").toInt(), 3);
    }

    void outsideChanges()
    {
        const QString p = d + "/o.txt";
        put(p, "jeden\n");
        start({ p });
        put(p, "dwa dwa\n");
        v->editor.checkAll();
        QCOMPARE(doc()->text(), QStringLiteral("dwa dwa\n"));      // nic tu nie zmieniano: wczytuje się sam
        QTRY_VERIFY(edit()->hasActiveFocus());
        type("x");
        put(p, "obcy tekst\n");
        key(Qt::Key_S, Qt::ControlModifier);
        QVERIFY(asking());
        QCOMPARE(get(p), QByteArray("obcy tekst\n"));
        shot("3-nowszy");
        answer("no");
        QVERIFY(item("staleBar")->isVisible() && doc()->modified());
        key(Qt::Key_S, Qt::ControlModifier); answer("over");
        QCOMPARE(get(p), QByteArray("xdwa dwa\n"));
        QVERIFY(!item("staleBar")->isVisible());
        QFile::remove(p);
        v->editor.checkAll();
        QVERIFY(doc()->missing() && item("staleBar")->isVisible());
        type("y"); key(Qt::Key_S, Qt::ControlModifier);
        QVERIFY(!asking());
        QCOMPARE(get(p), QByteArray("xydwa dwa\n"));
        // znak spoza kodowania
        doc()->setEncoding("ISO-8859-2");
        doc()->replace(0, 0, QStringLiteral("€"));
        key(Qt::Key_S, Qt::ControlModifier);
        QVERIFY(asking()); QCOMPARE(get(p), QByteArray("xydwa dwa\n"));
        answer("yes");
        QCOMPARE(get(p), QByteArray("€xydwa dwa\n"));
        // odmowa zapisu nie gubi tekstu
        if (::geteuid() != 0) {
            doc()->replace(0, 0, "z");
            QFile::setPermissions(p, QFile::ReadOwner); QFile::setPermissions(d, QFile::ReadOwner | QFile::ExeOwner);
            key(Qt::Key_S, Qt::ControlModifier);
            QFile::setPermissions(d, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QCOMPARE(w->property("noteKind").toString(), QStringLiteral("error"));
            QVERIFY(doc()->modified());
            QCOMPARE(get(p), QByteArray("€xydwa dwa\n"));
        }
    }

    void tabsAndClosing()
    {
        put(d + "/1.txt", "1"); put(d + "/2.txt", "2");
        start({ d + "/1.txt", d + "/2.txt", d + "/1.txt" });
        QCOMPARE(v->editor.count(), 2);
        QCOMPARE(w->property("current").toInt(), 0);
        QTRY_VERIFY(edit()->hasActiveFocus());
        type("a"); key(Qt::Key_Tab, Qt::ControlModifier);
        QCOMPARE(doc()->name(), QStringLiteral("2.txt"));
        QTRY_VERIFY(edit()->hasActiveFocus());
        type("b");
        shot("4-karty");
        w->close(); QVERIFY(w->isVisible() && asking());
        answer("yes"); QVERIFY(asking());                    // druga karta
        answer("no"); QVERIFY(w->isVisible());
        QCOMPARE(v->editor.count(), 2);                      // rezygnacja: nic nie znika
        QCOMPARE(get(d + "/1.txt"), QByteArray("a1"));
        key(Qt::Key_W, Qt::ControlModifier); QVERIFY(asking()); answer("drop");
        QCOMPARE(v->editor.count(), 1);
        QCOMPARE(doc()->name(), QStringLiteral("1.txt"));
        QCOMPARE(get(d + "/2.txt"), QByteArray("2"));
        w->close(); QVERIFY(!w->isVisible());
    }

    void chooser()
    {
        // udawane okno wyboru: odpowiada ścieżką z pliku
        put(QDir::homePath() + "/bin/kafel-pliki", "#!/bin/sh\ncat > \"$HOME/prosba\"\ncat \"$HOME/odpowiedz\"\n");
        QFile::setPermissions(QDir::homePath() + "/bin/kafel-pliki", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        if (QFileInfo::exists(QCoreApplication::applicationDirPath() + "/kafel-pliki")) qputenv("KAFEL_PLIKI_CHOOSER", (QDir::homePath() + "/bin/kafel-pliki").toUtf8());
        start({});
        QCOMPARE(doc()->name(), QStringLiteral("Bez nazwy"));
        QTRY_VERIFY(edit()->hasActiveFocus());
        type("tekst");
        put(QDir::homePath() + "/odpowiedz", "");           // zrezygnowano
        key(Qt::Key_S, Qt::ControlModifier); QVERIFY(v->editor.choosing());
        QTRY_VERIFY(!v->editor.choosing());
        QVERIFY(doc()->modified() && doc()->path().isEmpty());
        QVERIFY(get(QDir::homePath() + "/prosba").contains("\"save\""));
        put(QDir::homePath() + "/odpowiedz", "{\"paths\":[\"" + (d + "/nowy.txt").toUtf8() + "\"]}");
        w->close(); answer("yes");                           // zamknięcie dokańcza się po zapisie
        QTRY_VERIFY(!w->isVisible());
        QCOMPARE(get(d + "/nowy.txt"), QByteArray("tekst"));
        start({});
        key(Qt::Key_O, Qt::ControlModifier);
        QTRY_COMPARE(doc()->name(), QStringLiteral("nowy.txt"));
        QCOMPARE(v->editor.count(), 1);                      // pusta karta ustąpiła miejsca
    }

    void recovery()
    {
        v.reset();
        QVERIFY(drafts().isEmpty());
        const QString p = d + "/r.txt";
        put(p, "stare\n");
        start({ p });
        QTRY_VERIFY(edit()->hasActiveFocus());
        type("nowe ");
        QTRY_VERIFY_WITH_TIMEOUT(!drafts().isEmpty(), 5000);
        QCOMPARE(QFileInfo(drafts().first()).permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
        // awaria: kopia katalogu bez blokady; działający program swojego nie oddaje
        const QByteArray draft = get(drafts().first());
        { Editor other; QCOMPARE(other.recover(), 0); QCOMPARE(other.count(), 0); }
        QCOMPARE(drafts().size(), 1);
        key(Qt::Key_S, Qt::ControlModifier);
        QTRY_VERIFY_WITH_TIMEOUT(drafts().isEmpty(), 5000);  // zapisane: szkic znika
        put(p, "stare\n");
        put(state + "/padniety/1.json", draft);
        put(state + "/zepsuty/1.json", "{");
        start({ p });
        QCOMPARE(v->editor.count(), 1);
        QCOMPARE(doc()->text(), QStringLiteral("nowe stare\n"));
        QVERIFY(doc()->modified() && doc()->recovered());
        QCOMPARE(w->property("recovered").toInt(), 1);
        QVERIFY(!QFileInfo::exists(state + "/padniety"));
        QVERIFY(QFileInfo::exists(state + "/zepsuty/1.json"));       // nieczytelnego nie usuwamy
        shot("5-odzyskane");
        v.reset();
        QCOMPARE(drafts().size(), 1);
    }

    void looks()
    {
        QCOMPARE(Highlighter::kindOf("a.cpp", ""), Highlighter::CLike);
        QCOMPARE(Highlighter::kindOf("bez", "#!/bin/sh"), Highlighter::Hash);
        QCOMPARE(Highlighter::kindOf("a.txt", ""), Highlighter::Plain);
        QByteArray code = "// Przykład: \"nie napis\"\n#include <QString>\n\n/* dwa\n   wiersze */\nstatic int suma(const QList<int> &liczby)\n{\n    int s = 0;                  // na razie nic\n    for (int l : liczby) s += l * 2;\n    return s > 100 ? 100 : s;\n}\n\nconst char *napis = \"Zażółć \\\" gęślą // jaźń\";\n";
        for (int i = 0; i < 60; ++i) code += "void f" + QByteArray::number(i) + "() { return; }\n";
        put(d + "/kod.cpp", code);
        start({ d + "/kod.cpp" });
        QTextDocument *t = qvariant_cast<QQuickTextDocument *>(edit()->property("textDocument"))->textDocument();
        QTRY_VERIFY(!t->firstBlock().layout()->formats().isEmpty());
        const auto f = t->firstBlock().layout()->formats();
        QCOMPARE(f.size(), 1); QCOMPARE(f[0].start, 0);      // cały wiersz to komentarz
        QCOMPARE(t->findBlockByNumber(4).layout()->formats().value(0).format.foreground(), f[0].format.foreground());
        QVERIFY(!doc()->modified());
        shot("1-kod");
        act("about");
        QVERIFY(item("about")->isVisible() && w->property("busy").toBool());
        shot("o-programie");
        key(Qt::Key_Return);
        QVERIFY(!item("about")->isVisible() && !doc()->modified());
        QTRY_VERIFY(edit()->hasActiveFocus());
        key(Qt::Key_End, Qt::ControlModifier);
        QTRY_VERIFY(edit()->parentItem()->parentItem()->property("contentY").toReal() > 100);
        key(Qt::Key_PageUp); QVERIFY(doc()->place(edit()->property("cursorPosition").toInt()).value("line").toInt() < 70);
    }

    void textSize()                                             // powrót do domyślnej z menu i Ctrl+0, zapamiętany
    {
        start({});
        for (const bool menu : { true, false }) {
            act("bigger"); act("bigger");
            QCOMPARE(w->property("size").toInt(), 16);
            if (menu) act("normal"); else key(Qt::Key_0, Qt::ControlModifier);
            QCOMPARE(w->property("size").toInt(), 14);
            QCOMPARE(v->shell.pref("size", 0).toInt(), 14);
        }
    }
    void bigFile()
    {
        QByteArray b;
        while (b.size() < 4 << 20) b += "wiersz numer " + QByteArray::number(b.size()) + " zwykłego tekstu\n";
        put(d + "/wielki.txt", b);
        QElapsedTimer t; t.start();
        start({ d + "/wielki.txt" });
        w->grabWindow();
        qInfo("4 MB: %lld ms", t.elapsed());
        QVERIFY(t.elapsed() < 15000);
        QVERIFY(edit()->flags() & QQuickItem::ItemObservesViewport);
        QTRY_VERIFY(edit()->hasActiveFocus());
        t.restart(); type("abcde"); QCoreApplication::processEvents();
        qInfo("5 liter: %lld ms", t.elapsed());
        QVERIFY(t.elapsed() < 2500);
        // po skoku w inne miejsce widać tamtejsze wiersze, a nie pustkę
        const auto ink = [this] { const QImage im = w->grabWindow(); int n = 0; for (int y = 60; y < im.height() - 60; ++y) for (int x = 120; x < 400; ++x) n += qGray(im.pixel(x, y)) < 128; return n; };
        const int top = ink();
        key(Qt::Key_End, Qt::ControlModifier); QTest::qWait(100);
        QVERIFY(ink() > top / 2);
        QMetaObject::invokeMethod(qvariant_cast<QObject *>(w->property("view")), "goTo", Q_ARG(QVariant, 50000)); QTest::qWait(100);
        QVERIFY(ink() > top / 2);
        shot("6-wielki");
        QCOMPARE(doc()->text().toUtf8(), "abcde" + b);
        QVERIFY(doc()->modified());
    }
};

int main(int argc, char **argv)
{
    TestHome home;
    QGuiApplication app(argc, argv);
    EditorApp::setup();
    TestEdytor t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_edytor.moc"
