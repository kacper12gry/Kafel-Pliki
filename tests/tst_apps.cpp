#include "home.h"
#include "apps.h"

#include <QTest>

class TestApps : public QObject
{
    Q_OBJECT
    QString h = QDir::homePath(), data = h + "/share/applications/";
    void app(const QString &id, const QByteArray &rest) { put(data + id, "[Desktop Entry]\nType=Application\nName=" + id.toUtf8() + "\n" + rest + "\n[Desktop Action x]\nExec=zle\n"); }
private slots:
    void initTestCase()
    {
        app("kate.desktop", "Exec=kate %U\nMimeType=text/plain;");
        app("napisy.desktop", "Exec=napisy %f\nMimeType=text/plain;");
        app("ukryty.desktop", "Exec=u %f\nHidden=true\nMimeType=text/plain;");
        put(h + "/etc/kafel-mimeapps.list", "[Default Applications]\ntext/plain=niema.desktop;kate.desktop;\n");
    }
    void defaults()
    {
        Apps a;
        QCOMPARE(a.defaultFor("text/plain").value("id").toString(), QString("kate.desktop"));
        QCOMPARE(a.defaultFor("text/x-python").value("id").toString(), QString("kate.desktop"));     // przez typ ogólniejszy
        QVERIFY(a.defaultFor("image/png").isEmpty());
        QCOMPARE(a.appsFor("text/plain").size(), 2);
        put(h + "/config/mimeapps.list", "# moje\n[Added Associations]\nimage/png=kate.desktop;\n\n[Default Applications]\nvideo/mp4=x.desktop\n");
        QVERIFY(a.setDefault("text/plain", "napisy.desktop"));
        QCOMPARE(a.defaultFor("text/plain").value("id").toString(), QString("napisy.desktop"));
        QCOMPARE(a.defaultFor("image/png").value("id").toString(), QString("kate.desktop"));
        const QByteArray c = get(h + "/config/mimeapps.list");
        QVERIFY(c.startsWith("# moje\n[Added Associations]\nimage/png=kate.desktop;\n") && c.contains("video/mp4=x.desktop\n"));
        QVERIFY(a.setDefault("text/plain", "kate.desktop"));
        QCOMPARE(get(h + "/config/mimeapps.list").count("text/plain="), 1);
    }
    void execLines()
    {
        QCOMPARE(Apps::splitExec("a \"b c\" d\\e \"x\\\"y\\$\" \"\""), QStringList({ "a", "b c", "d\\e", "x\"y$", "" }));
        Apps::App a; a.name = "N"; a.icon = "i";
        const QStringList two { "/a b.txt", "/$(rm -rf x);.txt" };
        a.exec = "p %U"; auto c = Apps::commands(a, two);
        QCOMPARE(c.size(), 1); QCOMPARE(c[0].args[0], QString("file:///a%20b.txt"));
        a.exec = "p --x %f"; c = Apps::commands(a, two);
        QCOMPARE(c.size(), 2); QCOMPARE(c[1].args, QStringList({ "--x", two[1] }));                   // nazwa pliku to jeden argument
        a.exec = "p %i -t %c 100%%"; c = Apps::commands(a, { "/z" });
        QCOMPARE(c[0].args, QStringList({ "--icon", "i", "-t", "N", "100%", "/z" }));
        a.exec = "p %u"; c = Apps::commands(a, {});
        QCOMPARE(c.size(), 1); QVERIFY(c[0].args.isEmpty());
    }
    void launches()
    {
        const QString s = h + "/bin/prog", out = h + "/wynik";
        put(s, "#!/bin/sh\nprintf '%s|' \"$@\" > '" + out.toUtf8() + "'\n");
        QFile::setPermissions(s, QFile::Permissions(0x7700));
        app("prog.desktop", "Exec=" + s.toUtf8() + " %F\nMimeType=application/x-kafeltest;");
        put(h + "/a b.txt", "t"); put(h + "/c.txt", "t");
        Apps a;
        QCOMPARE(a.openWith({ h + "/a b.txt", h + "/c.txt" }, "prog.desktop"), QString());
        QTRY_COMPARE(get(out), (h + "/a b.txt|" + h + "/c.txt|").toUtf8());
        QVERIFY(!a.openWith({ h + "/c.txt" }, "kate-ktorego-nie-ma.desktop").isEmpty());
    }
};

int main(int argc, char **argv) { TestHome h; const QString usr = h.dir.path() + "/usr"; QDir().mkpath(usr); QFile::link("/usr/share/mime", usr + "/mime");
    qputenv("XDG_DATA_DIRS", usr.toUtf8());      // baza typów prawdziwa, programy tylko testowe
    QCoreApplication a(argc, argv); TestApps t; return QTest::qExec(&t, argc, argv); }
#include "tst_apps.moc"
