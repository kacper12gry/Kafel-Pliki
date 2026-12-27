#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// Tekst z pliku i z powrotem: kodowanie, znacznik BOM i końce wierszy zostają takie, jakie były.
namespace TextFile {
constexpr qint64 Limit = 8 << 20;                           // większe zacinałyby okno

struct Look {
    QString encoding = QStringLiteral("UTF-8");             // UTF-8 | UTF-16LE | UTF-16BE | Windows-1250 | ISO-8859-2
    bool bom = false, crlf = false;
    bool operator==(const Look &) const = default;
};
struct Stamp {                                              // czy to nadal ten sam plik i ta sama treść
    qint64 time = 0, size = -1;
    quint64 inode = 0;
    bool operator==(const Stamp &) const = default;
};
struct Loaded { QString text, error; Look look; Stamp stamp; bool exact = true; };      // exact: zapis bez zmian odda te same bajty

QStringList encodings();
// encoding: narzucone przez użytkownika, gdy zgadywanie zawiodło
Loaded load(const QString &path, const QString &encoding = {});
Loaded decode(const QByteArray &bytes, const QString &encoding = {});
// strange: pierwszy znak, którego nie ma w tym kodowaniu (wtedy wynik jest pusty)
QByteArray encode(const QString &text, const Look &look, QString *strange = nullptr);
QString save(const QString &path, const QByteArray &bytes);             // "" albo opis błędu
Stamp stamp(const QString &path);                                       // size -1: nie ma pliku
}
