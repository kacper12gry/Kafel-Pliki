#pragma once
// Osobny katalog domowy dla testu: nigdy nie dotyka prawdziwych plików, kosza ani ustawień
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>

struct TestHome {
    QTemporaryDir dir { QStringLiteral("/var/tmp/kafel-pliki-test-XXXXXX") };
    TestHome()
    {
        if (!dir.isValid()) qFatal("brak katalogu testowego");
        const QByteArray h = dir.path().toUtf8();
        qputenv("HOME", h);
        qputenv("XDG_DATA_HOME", h + "/share");
        qputenv("XDG_CONFIG_HOME", h + "/config");
        qputenv("XDG_CACHE_HOME", h + "/cache");
        qputenv("XDG_CONFIG_DIRS", h + "/etc");
        qputenv("XDG_CURRENT_DESKTOP", "Kafel");
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=" + h + "/nie-ma");       // nigdy prawdziwe dyski
        qputenv("KAFEL_USB_SYSFS", h + "/usb");                                 // ani telefony
        qputenv("KAFEL_PLIKI_MOUNTINFO", h + "/mountinfo");       // nigdy kosze prawdziwych dysków; brak pliku = brak dysków
        for (const char *d : { "/share/applications", "/config/kafel", "/cache", "/etc", "/bin" }) QDir().mkpath(dir.path() + QLatin1String(d));
        if (QDir::homePath() != dir.path()) qFatal("HOME nie jest testowy");
    }
};
inline void put(const QString &p, const QByteArray &c = "x") { QDir().mkpath(QFileInfo(p).path()); QFile f(p); if (!f.open(QIODevice::WriteOnly)) qFatal("zapis %s", qPrintable(p)); f.write(c); }
inline QByteArray get(const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<brak>"); }
