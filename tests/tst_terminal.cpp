// Terminal: ekran (sekwencje, historia, zawijanie), prawdziwe programy na pseudoterminalu i prawdziwe okno. KAFEL_PLIKI_SHOTS=/katalog – także zrzuty.
#include "home.h"
#include "terminal.h"
#include "terminalapp.h"

#include <QClipboard>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QProcess>
#include <QQuickItem>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

class TestTerminal : public QObject
{
    Q_OBJECT
    std::unique_ptr<TerminalApp> v;
    QQuickWindow *w = nullptr;

    static QString row(const Screen &s, int y)
    {
        QString t = s.text({ { s.screenLine() + y, 0 }, { s.screenLine() + y, s.cols() } });
        while (t.endsWith(' ')) t.chop(1);
        return t;
    }
    static QStringList all(const Screen &s) { QStringList out; for (int y = 0; y < s.rows(); ++y) out << row(s, y); while (!out.isEmpty() && out.last().isEmpty()) out.removeLast(); return out; }
    void start(const QStringList &command, const QString &dir = QDir::homePath())
    {
        v.reset();
        v = std::make_unique<TerminalApp>(command, dir);
        w = v->window();
        QVERIFY(w);
        w->requestActivate();
        QVERIFY(QTest::qWaitForWindowExposed(w));
    }
    Terminal *term() { return qvariant_cast<Terminal *>(w->property("term")); }
    int current() { return w->property("current").toInt(); }
    QString shown() { return all(term()->screen()).join('\n'); }
    void type(const QString &s) { for (const QChar c : s) QTest::keyClick(w, c.toLatin1()); }
    void act(const char *id) { QMetaObject::invokeMethod(w, "act", Q_ARG(QVariant, QString::fromLatin1(id))); }
    QQuickItem *item(const char *name) { return w->findChild<QQuickItem *>(name); }
    QQuickItem *ended() { return term() ? term()->parentItem()->findChild<QQuickItem *>("ended") : nullptr; }
    void answer(const char *id) { QMetaObject::invokeMethod(item("ask"), "answer", Q_ARG(QVariant, QString::fromLatin1(id))); }
    QPoint cell(int x, int y)
    {
        const QRectF r = term()->inputMethodQuery(Qt::ImCursorRectangle).toRectF();
        const auto &s = term()->screen();
        return term()->mapToScene(QPointF(r.x() + (x - s.cursorX() + 0.5) * r.width(), r.y() + (y - s.cursorY() + 0.5) * r.height())).toPoint();
    }
    void shot(const char *name)
    {
        const QString dir = qEnvironmentVariable("KAFEL_PLIKI_SHOTS");
        if (dir.isEmpty()) return;
        QTest::qWait(400);
        QVERIFY(w->grabWindow().save(dir + "/terminal-" + name + ".png"));
    }

private slots:
    void init() { QTest::failOnWarning(QRegularExpression("Binding loop|TypeError|ReferenceError|Unable to assign")); }
    void initTestCase()
    {
        qputenv("SHELL", "/bin/sh"); qputenv("PS1", "$ "); qunsetenv("ENV");
    }
    void cleanupTestCase() { v.reset(); }

    // ---- ekran
    void basics()
    {
        Screen s(10, 4);
        s.feed("abc\r\n\tx\x1b[2;3Hżół\x1b[1mć");
        QCOMPARE(all(s), QStringList({ "abc", "  żółć  x" }));
        QCOMPARE(s.line(s.screenLine() + 1).cells[5].attr, quint16(Cell::Bold));
        s.feed("\x1b[2J\x1b[Habcdefghijkl");
        QCOMPARE(all(s), QStringList({ "abcdefghij", "kl" }));
        QVERIFY(s.line(s.screenLine()).wrapped);
        s.feed("\x1b[H\x1b[2@\x1b[2;1H\x1b[P\x1b[2C\x1b[4hX\x1b[4l");
        QCOMPARE(all(s), QStringList({ "  abcdefgh", "l X" }));
        s.feed("\x1b[H\x1b[2J\x1b(0lqk\x1b(B\x0e");
        QCOMPARE(row(s, 0), QString("┌─┐"));
    }
    void brokenInput()                                          // śmieci nie mogą wyjść poza ekran ani zepsuć tego, co po nich
    {
        Screen s(12, 5);
        s.reply = [](const QByteArray &) {};
        QRandomGenerator r(7);
        const QByteArray often = "\x1b[];?0123456789:mHJKLMPSTXrhl@\x07\xe4\xb8\xad\xf0\x9f\x98\x80 \"$!q";
        for (int i = 0; i < 400000; ++i) {
            const char c = r.bounded(4) ? often[r.bounded(int(often.size()))] : char(r.bounded(256));
            s.feed(&c, 1);
            if (i % 5000 == 0) s.resize(2 + r.bounded(40), 1 + r.bounded(20));
            if (i % 5000 == 1) { s.find("a", false); s.text({ { s.firstLine(), 0 }, { s.endLine(), 0 } }); s.word({ s.screenLine(), 0 }); s.urlAt({ s.screenLine(), 1 }); }
        }
        for (qint64 n = s.screenLine(); n < s.endLine(); ++n) QCOMPARE(int(s.line(n).cells.size()), s.cols());
        s.feed("\x18\x1b[?1049l\x1b" "c\x1b[Hdalej");
        QCOMPARE(row(s, 0), QString("dalej"));
    }
    void wide()
    {
        Screen s(6, 3);
        s.feed("ab中文字");
        QCOMPARE(all(s), QStringList({ "ab中文", "字" }));
        s.feed("\x1b[1;4HX");                                   // nadpisana połowa znika cała
        QCOMPARE(row(s, 0), QString("ab X文"));
        s.feed("\x1b[2;1H\x1b[2@");                             // wstawienie przed szerokim znakiem go nie rozcina
        QCOMPARE(row(s, 1), QString("  字"));
        s.feed("\x1b[2P\x1b[3;1He\xcc\x81-");
        QCOMPARE(row(s, 2), QString::fromUtf8("e\xcc\x81-"));
        s.feed("\x1b[H\x1b[2Jabcde中");                          // nie mieści się na końcu wiersza
        QCOMPARE(all(s), QStringList({ "abcde", "中" }));
        s.resize(7, 3);
        QCOMPARE(row(s, 0), QString("abcde中"));
    }
    void colors()
    {
        Screen s(20, 2);
        s.feed("\x1b[31;1ma\x1b[38;5;200mb\x1b[38;2;1;2;3mc\x1b[48:2::4:5:6md\x1b[4:3me\x1b[24;7mf\x1b[0mg\x1b[97mh");
        const auto &c = s.line(s.screenLine()).cells;
        QCOMPARE(c[0].fg, quint32(Cell::Indexed | 1));
        QCOMPARE(c[1].fg, quint32(Cell::Indexed | 200));
        QCOMPARE(c[2].fg, quint32(Cell::Rgb | 0x010203));
        QCOMPARE(c[3].bg, quint32(Cell::Rgb | 0x040506));
        QVERIFY(c[4].attr & Cell::Curly && c[4].attr & Cell::Underline);
        QCOMPARE(c[5].attr, quint16(Cell::Bold | Cell::Inverse));
        QCOMPARE(c[6].fg + c[6].bg + c[6].attr, 0u);
        QCOMPARE(c[7].fg, quint32(Cell::Indexed | 15));
    }
    void history()
    {
        Screen s(10, 3, 5);
        for (int i = 0; i < 10; ++i) s.feed(QByteArray::number(i) + "\r\n");
        QCOMPARE(all(s), QStringList({ "8", "9" }));
        QCOMPARE(s.screenLine() - s.firstLine(), 5);
        QCOMPARE(s.text({ { s.firstLine(), 0 }, { s.endLine() - 1, 0 } }), QString("3\n4\n5\n6\n7\n8\n9\n"));
        s.feed("\x1b[?1049h\x1b[Hvim\n\n\n\n\n");                 // drugi ekran nie dopisuje historii
        QCOMPARE(s.screenLine() - s.firstLine(), 5);
        s.feed("\x1b[?1049l");
        QCOMPARE(all(s), QStringList({ "8", "9" }));
        s.feed("\x1b[3J");
        QCOMPARE(s.screenLine(), s.firstLine());
    }
    void rewrap()
    {
        Screen s(10, 4);
        s.feed("pierwszy wiersz jest długi\r\nkrótki\r\n$ ls");
        QCOMPARE(all(s), QStringList({ "iersz jest", " długi", "krótki", "$ ls" }));
        const QString before = s.text({ { s.firstLine(), 0 }, { s.endLine() - 1, 10 } });
        s.resize(30, 4);
        QCOMPARE(all(s), QStringList({ "pierwszy wiersz jest długi", "krótki", "$ ls" }));
        QCOMPARE(s.cursorX(), 4); QCOMPARE(s.cursorY(), 2);
        s.resize(7, 2);
        s.resize(10, 4);
        QCOMPARE(s.text({ { s.firstLine(), 0 }, { s.endLine() - 1, 10 } }).trimmed(), before.trimmed());
        s.feed("X");
        QVERIFY(before.endsWith("$ ls") && s.text({ { s.firstLine(), 0 }, { s.endLine() - 1, 10 } }).contains("$ lsX"));
        // zmiana wielkości, gdy działa vim: zwykły ekran składa się na nowo pod spodem
        s.resize(30, 4);
        s.feed("\x1b[?1049hvim");
        s.resize(12, 3); s.resize(30, 4);
        s.feed("\x1b[?1049l");
        QCOMPARE(all(s), QStringList({ "pierwszy wiersz jest długi", "krótki", "$ lsX" }));
        QCOMPARE(s.cursorX(), 5);
    }
    void answers()
    {
        Screen s(80, 24);
        QByteArray got;
        s.reply = [&](const QByteArray &d) { got += d; };
        s.paper = 0x102030;
        s.feed("\x1b[5;7H\x1b[6n\x1b[c\x1b]11;?\x07\x1b[?2004h\x1b[?2004$p\x1b[?9999$p");
        QCOMPARE(got, QByteArray("\x1b[5;7R\x1b[?62;22c\x1b]11;rgb:1010/2020/3030\x1b\\\x1b[?2004;1$y\x1b[?9999;0$y"));
        QString title;
        s.titleChanged = [&](const QString &t) { title = t; };
        s.feed("\x1b]0;za\xc5\xbc\xc3\xb3\xc5\x82\xc4\x87\x07");
        QCOMPARE(title, QString("zażółć"));
        got.clear();
        s.feed("\x1b[21t\x1b]52;c;?\x07");                       // tytułu i schowka terminal nie oddaje: ktoś mógłby w nich podstawić polecenie
        QVERIFY(got.isEmpty());
    }
    void words()
    {
        Screen s(20, 5);
        s.feed("patrz (https://kafel.example/a_(b)/c?d=1), dalej");
        const auto w = s.word({ s.screenLine(), 1 });
        QCOMPARE(s.text(w), QString("patrz"));
        Screen::Range r;
        QCOMPARE(s.urlAt({ s.screenLine() + 1, 3 }, &r), QString("https://kafel.example/a_(b)/c?d=1"));
        QCOMPARE(r.from.col, 7);
        QCOMPARE(s.urlAt({ s.screenLine(), 1 }), QString());
        s.feed("\r\n\x1b]8;;https://a.example/\x1b\\tu\x1b]8;;\x1b\\ \x1b]8;;file:///etc/passwd\x1b\\tam\x1b]8;;\x1b\\");
        QCOMPARE(s.urlAt({ s.screenLine() + 3, 1 }), QString("https://a.example/"));
        QCOMPARE(s.urlAt({ s.screenLine() + 3, 4 }), QString());
        QCOMPARE(int(s.find("KAFEL", false).size()), 1);
        QCOMPARE(int(s.find("KAFEL", true).size()), 0);
        QCOMPARE(s.text(s.find("example/a_(b)", true).at(0)), QString("example/a_(b)"));       // przez granicę wierszy
    }
    void keys()
    {
        using T = Terminal;
        QCOMPARE(T::encodeKey(Qt::Key_Up, {}, {}, false), QByteArray("\x1b[A"));
        QCOMPARE(T::encodeKey(Qt::Key_Up, {}, {}, true), QByteArray("\x1bOA"));
        QCOMPARE(T::encodeKey(Qt::Key_Right, Qt::ControlModifier, {}, true), QByteArray("\x1b[1;5C"));
        QCOMPARE(T::encodeKey(Qt::Key_Delete, Qt::ShiftModifier, {}, false), QByteArray("\x1b[3;2~"));
        QCOMPARE(T::encodeKey(Qt::Key_F1, {}, {}, false), QByteArray("\x1bOP"));
        QCOMPARE(T::encodeKey(Qt::Key_F5, Qt::ControlModifier, {}, false), QByteArray("\x1b[15;5~"));
        QCOMPARE(T::encodeKey(Qt::Key_F11, {}, {}, false), QByteArray("\x1b[23~"));
        QCOMPARE(T::encodeKey(Qt::Key_C, Qt::ControlModifier, "\x03", false), QByteArray("\x03"));
        QCOMPARE(T::encodeKey(Qt::Key_Space, Qt::ControlModifier, " ", false), QByteArray(1, '\0'));
        QCOMPARE(T::encodeKey(Qt::Key_B, Qt::AltModifier, "b", false), QByteArray("\x1b" "b"));
        QCOMPARE(T::encodeKey(Qt::Key_A, {}, "ą", false), QByteArray("ą"));
        QCOMPARE(T::encodeKey(Qt::Key_Shift, Qt::ShiftModifier, {}, false), QByteArray());
    }
    void likeTmux()                                             // te same losowe sekwencje w tmuksie i tutaj dają ten sam ekran
    {
        const QString tmux = QStandardPaths::findExecutable("tmux");
        if (tmux.isEmpty()) QSKIP("brak tmux");
        QTemporaryDir dir;
        const QStringList base { "-S", dir.path() + "/s", "-f", "/dev/null" };
        const auto run = [&](const QStringList &a) { QProcess p; p.start(tmux, base + a); p.waitForFinished(5000); return p.readAllStandardOutput(); };
        QRandomGenerator r(QByteArray(qgetenv("KAFEL_SEED")).toUInt() ? qgetenv("KAFEL_SEED").toUInt() : 1);
        const int rounds = 25, W = 40, H = 12;
        QList<QByteArray> streams;
        for (int i = 0; i < rounds; ++i) {
            QByteArray d;
            const auto n = [&](int max) { return QByteArray::number(r.bounded(max + 1)); };
            for (int k = 0; k < 120; ++k) {
                // w zapełnionym wierszu (zawinięcie dopiero czeka) tmux działa inaczej niż xterm, więc przed poleceniem kolumna wprost
                const int op = r.bounded(20);
                if (op < 14) d += "\x1b[" + n(W) + '`';
                switch (op) {
                case 0: d += "\x1b[" + n(H + 1) + ';' + n(W + 1) + 'H'; break;
                case 1: d += "\x1b[" + n(2) + 'K'; break;
                case 2: d += "\x1b[" + n(1) + 'J'; break;
                case 3: d += "\x1b[" + n(5) + "ABCEFG"[r.bounded(6)]; break;
                case 4: d += "\x1b[r\x1b[" + n(H) + "d\x1b[" + n(4) + "LM"[r.bounded(2)] + '\r'; break;      // tmux robi to także poza regionem i zostawia kursor w kolumnie; xterm nie
                case 5: d += "\x1b[" + n(W - 8) + "`\x1b[" + n(6) + "@X"[r.bounded(2)]; break;      // na końcu wiersza tmux nie kasuje tego, co powinno wypaść
                case 6: { const int t = 1 + r.bounded(H - 1); d += "\x1b[" + QByteArray::number(t) + ';' + QByteArray::number(t + 1 + r.bounded(H - t)) + 'r'; break; }
                case 7: d += "\x1b[r"; break;
                case 8: d += "\x1b[" + n(3) + "ST"[r.bounded(2)]; break;
                case 9: d += r.bounded(2) ? "\x1bM" : "\x1b" "D"; break;
                case 10: d += r.bounded(2) ? "\x1b" "7" : "\x1b" "8"; break;
                case 11: d += r.bounded(3) ? "\x1b[" + n(W) + '`' : "\x1b[9`\b"; break;
                // bez wstawiania i szerokich znaków: tmux przy zawijaniu gubi w nich znak, a połówki zostawia inaczej – to sprawdzają basics() i wide()
                case 12: d += "\x1b[1m"; break;
                case 13: d += "\x1b[" + n(H) + 'd'; break;
                case 14: case 15: d += "\r\n"; break;
                default: for (int j = r.bounded(30); j >= 0; --j) d += char('a' + r.bounded(26));
                }
            }
            streams << d;
            QFile f(dir.path() + "/" + QString::number(i)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(d);
        }
        run({ "new-session", "-d", "-x", QString::number(W), "-y", QString::number(H), "stty raw -echo; exec sleep 50" });
        run({ "set", "-g", "status", "off" });
        for (int i = 0; i < rounds; ++i) run({ "new-window", "-d", "-t", QString::number(100 + i), "stty raw -echo; cat " + dir.path() + "/" + QString::number(i) + "; exec sleep 50" });
        QStringList bad;
        for (int i = 0; i < rounds; ++i) {
            Screen s(W, H);
            s.feed(streams[i]);
            QStringList want;
            for (int k = 0; k < 40; ++k) {                      // tmux dostaje dane po swojemu; obciążony komputer potrzebuje chwili
                want.clear();
                for (QString l : QString::fromUtf8(run({ "capture-pane", "-p", "-t", QString::number(100 + i) })).split('\n')) { while (l.endsWith(' ')) l.chop(1); want << l; }
                while (!want.isEmpty() && want.last().isEmpty()) want.removeLast();
                if (all(s) == want) break;
                QTest::qWait(50);
            }
            if (all(s) != want) { bad << QString::number(i); if (bad.size() == 1) qInfo().noquote() << "\n--- tmux\n" + want.join('\n') + "\n--- Kafel\n" + all(s).join('\n') + "\n---\n" << streams[i].toPercentEncoding("[;? ").replace("%1B", "\nESC"); }
        }
        run({ "kill-server" });
        QVERIFY2(bad.isEmpty(), qPrintable("inne niż tmux: " + bad.join(' ')));
    }
    void speed()
    {
        QByteArray d;
        for (int i = 0; d.size() < 20'000'000; ++i) d += "\x1b[3" + QByteArray::number(i % 8) + "m" + QByteArray::number(i) + " zwykły tekst w kolorze, jaki wypisuje kompilator\x1b[0m\r\n";
        Screen s(120, 40);
        QElapsedTimer t; t.start();
        s.feed(d);
        qInfo("%.0f MB/s", d.size() / 1e6 / (t.nsecsElapsed() / 1e9));
        t.restart(); s.resize(77, 40); qInfo("zmiana szerokości przy pełnej historii: %lld ms", t.elapsed());
        QVERIFY(t.elapsed() < 500);
    }

    // ---- okno
    void shell()
    {
        QDir(QDir::homePath()).mkpath("praca");
        start({});
        QTRY_VERIFY(shown().contains("$"));
        type("echo $TERM $((6*7)); stty size\r");
        QTRY_VERIFY(shown().contains("xterm-256color 42\n" + QString::number(term()->rows()) + " " + QString::number(term()->cols())));
        w->resize(500, 300);
        QTRY_VERIFY(term()->cols() < 70);
        type("stty size\r");
        QTRY_VERIFY(shown().contains("\n" + QString::number(term()->rows()) + " " + QString::number(term()->cols())));
        type("cd praca\r");
        QTRY_COMPARE(term()->directory(), QDir(QDir::homePath() + "/praca").canonicalPath());
        act("tab");                                             // nowa karta w tym samym katalogu
        QCOMPARE(current(), 1);
        type("pwd\r");
        QTRY_VERIFY(shown().contains("/praca"));
        shot("karty");
        type("exit\r");
        QTRY_COMPARE(current(), 0);
        QVERIFY(term()->hasActiveFocus());
    }
    void closing()
    {
        type("cat\r");
        QTRY_COMPARE(term()->busyWith(), QString("cat"));
        w->close();
        QVERIFY(w->isVisible());
        QTRY_VERIFY(item("ask")->isVisible());
        shot("pytanie");
        answer("no");
        QVERIFY(w->isVisible() && term()->hasActiveFocus());
        QTest::keyClick(w, Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(term()->busyWith(), QString());
        type("exit 0\r");
        QTRY_VERIFY(!w->isVisible());                           // ostatnia karta zamyka okno
    }
    void mouse()
    {
        start({ "sh", "-c", "printf 'pierwszy drugi\\n中文 trzeci\\n'; exec cat" });
        QTRY_VERIFY(shown().contains("trzeci"));
        QTest::mouseDClick(w, Qt::LeftButton, {}, cell(11, 0));
        QTRY_COMPARE(term()->selection(), QString("drugi"));
        act("copy");
        QCOMPARE(QGuiApplication::clipboard()->text(), QString("drugi"));
        QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
        QTest::mousePress(w, Qt::LeftButton, {}, cell(9, 0) - QPoint(3, 0));
        QTest::mouseMove(w, cell(5, 1)); QTest::mouseMove(w, cell(8, 1) + QPoint(3, 0));
        QTest::mouseRelease(w, Qt::LeftButton, {}, cell(8, 1) + QPoint(3, 0));
        QCOMPARE(term()->selection(), QString("drugi\n中文 trze"));
        shot("zaznaczenie");
        type("x");                                              // pisanie zdejmuje zaznaczenie
        QVERIFY(!term()->selected());
        // program z obsługą myszy dostaje kliknięcia, a z Shiftem terminal
        term()->screen().feed("\x1b[?1000h\x1b[?1006h");
        QTest::mouseClick(w, Qt::LeftButton, {}, cell(2, 1));
        QTRY_VERIFY(shown().contains("^[[<0;3;2M^[[<0;3;2m"));
        term()->screen().feed("\x1b[?1000l");
        QTest::mouseClick(w, Qt::RightButton, {}, cell(2, 1));
        QTRY_VERIFY(item("menu")->isVisible());
        shot("menu");
        QMetaObject::invokeMethod(item("menu"), "hide");
    }
    void pasting()
    {
        QGuiApplication::clipboard()->setText("raz\ndwa\x1b[201~");
        act("paste");
        QVERIFY(item("ask")->isVisible());                      // kilka wierszy: pytanie
        QVERIFY(!shown().contains("raz"));
        answer("yes");
        QTRY_VERIFY(shown().contains("raz\n") && shown().contains("dwa[201~"));       // ESC wycięty
        term()->screen().feed("\x1b[?2004h");
        act("paste");
        QVERIFY(!item("ask")->isVisible());
        QTRY_VERIFY(shown().contains("^[[200~raz\n"));
        term()->screen().feed("\x1b[?2004l");
    }
    void scrolling()
    {
        start({ "sh", "-c", "seq 1 500; exec cat" });
        QTRY_VERIFY(shown().contains("500"));
        QVERIFY(term()->scrollMax() > 400);
        QTest::keyClick(w, Qt::Key_Home, Qt::ShiftModifier);
        QCOMPARE(term()->scrollTop(), 0.0);
        QTest::keyClick(w, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(item("find")->isVisible());
        type("25");
        QTRY_VERIFY(term()->found() == 1 + 4 + 10);              // 25; 125, 225, 325, 425; 250…259
        shot("szukanie");
        const int was = term()->foundAt();
        QTest::keyClick(w, Qt::Key_Return);
        QCOMPARE(term()->foundAt(), was - 1);
        QTest::keyClick(w, Qt::Key_Escape);
        QVERIFY(!item("find")->isVisible() && term()->hasActiveFocus());
        type("x");                                              // pisanie wraca na dół
        QCOMPARE(term()->scrollTop(), term()->scrollMax());
        const int size = term()->fontSize(), cols = term()->cols();
        QTest::keyClick(w, Qt::Key_Equal, Qt::ControlModifier);
        QCOMPARE(term()->fontSize(), size + 1);
        QVERIFY(term()->cols() <= cols);
        act("bigger");
        shot("wielkosc");
        act("normal");                                          // powrót jednym kliknięciem, zapamiętany
        QCOMPARE(term()->fontSize(), 14);
        QCOMPARE(v->shell.pref("size", 0).toInt(), 14);
    }
    void failing()
    {
        start({ "sh", "-c", "echo zle; exit 3" });
        QTRY_VERIFY(ended() && ended()->isVisible());
        QVERIFY(ended()->property("text").toString().contains("3") && shown().contains("zle"));
        QTest::keyClick(w, Qt::Key_Return);
        QTRY_VERIFY(!w->isVisible());
        start({ "nie-ma-takiego-programu" });
        QTRY_VERIFY(ended() && ended()->isVisible());
    }
    void arguments()
    {
        QStringList command; QString dir;
        QVERIFY(TerminalApp::parse({ "--workdir", "/usr", "-e", "vim", "-e", "--workdir" }, &command, &dir));
        QCOMPARE(command, QStringList({ "vim", "-e", "--workdir" }));
        QCOMPARE(dir, QString("/usr"));
        QVERIFY(!TerminalApp::parse({ "--version" }, &command, &dir));
    }
    void contrast()                                             // każda z 16 barw da się odczytać na każdej, w obu stylach
    {
        const auto light = [](QRgb c) { const auto p = [](int v) { return std::pow(v / 255.0, 2.2); }; return 0.2126 * p(qRed(c)) + 0.7152 * p(qGreen(c)) + 0.0722 * p(qBlue(c)); };
        for (const bool dark : { false, true }) {
            TerminalPainter p;
            p.setLook({ dark ? Qt::white : Qt::black, dark ? QColor("#17171a") : QColor(Qt::white), Qt::blue, dark });
            for (quint32 i = 0; i <= 16; ++i) for (quint32 j = 0; j <= 16; ++j) {
                const QRgb a = p.color(i == 16 ? 0 : Cell::Indexed | i, false), b = p.color(j == 16 ? 0 : Cell::Indexed | j, true);
                if (a == b) continue;
                const qreal x = light(p.readable(a, b)), y = light(b);
                QVERIFY2((qMax(x, y) + 0.05) / (qMin(x, y) + 0.05) > 3.5, qPrintable(QString("%1 na %2").arg(i).arg(j)));
            }
        }
    }
    void drawing()                                              // ramki i bloki stykają się bez przerw
    {
        start({ "sh", "-c", "printf '\\033[?25l██\\n██\\n│\\n│\\n╔═╦═╗ ┌─┬─┐ ╭──╮ ┏━┳┓\\n║ ║ ║ │ │ │ │  │ ┃ ┃┃\\n╠═╬═╣ ├─┼─┤ ╰──╯ ┗━┻┛\\n╚═╩═╝ └─┴─┘ ▁▂▃▄▅▆▇█ ░▒▓ ▖▗▘▙▚▛▜▝▞▟\\n\\033[31mczer\\033[32mziel\\033[33mżółt\\033[34mnieb\\033[35mfiol\\033[36mcyja\\033[0m \\033[1mgruby\\033[0m \\033[3mpochyły\\033[0m \\033[4mpod\\033[0m \\033[4:3mfala\\033[0m \\033[9mskreśl\\033[0m \\033[7modwr\\033[0m \\033[2mblady\\033[0m\\nzażółć gęślą jaźń 中文 日本語 😀 e\\314\\201\\n'; exec cat" });
        QTRY_VERIFY(shown().contains("jaźń"));
        QTest::qWait(100);
        const QImage i = term()->image();
        const QRectF r = term()->inputMethodQuery(Qt::ImCursorRectangle).toRectF();
        const int cw = int(r.width() * i.devicePixelRatio()), ch = int(r.height()), m = 4;
        const QRgb ink = term()->property("ink").value<QColor>().rgb();
        for (int y = 0; y < 2 * ch; ++y) for (int x = 0; x < 2 * cw; ++x) QCOMPARE(i.pixel(m + x, m + y), ink);
        for (int y = 2 * ch; y < 4 * ch; ++y) { bool any = false; for (int x = 0; x < cw; ++x) any |= i.pixel(m + x, m + y) == ink; QVERIFY2(any, qPrintable(QString::number(y))); }
        shot("rysowanie");
    }
};

int main(int argc, char **argv)
{
    TestHome home;
    QGuiApplication app(argc, argv);
    TerminalApp::setup();
    TestTerminal t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_terminal.moc"
