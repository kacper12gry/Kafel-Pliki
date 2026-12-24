#pragma once

#include <QObject>
#include <QStringList>

// Wygląd katalogu wybrany przez użytkownika: „symbol/kolor” w atrybucie rozszerzonym samego katalogu (user.kafel.folder).
// Zostaje przy zmianie nazwy, przenoszeniu, wyrzuceniu do kosza i kopiowaniu, a w katalogu nie przybywa żaden plik.
// Dysk bez atrybutów (FAT, exFAT) = błąd z wyjaśnieniem, nic się nie zapisuje.
class FolderLook : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList colors READ colors CONSTANT)
    Q_PROPERTY(QStringList symbols READ symbols CONSTANT)
public:
    using QObject::QObject;
    static QString get(const QString &path);                                  // "" = domyślny
    static void copy(const QString &from, const QString &to);
    static QStringList colors();
    static QStringList symbols();
    // symbol i kolor puste = domyślny; zwraca "" albo opis błędu (pierwszego)
    Q_INVOKABLE static QString set(const QStringList &paths, const QString &symbol, const QString &color);
    Q_INVOKABLE static QStringList parts(const QString &path);                 // [symbol, kolor]
};
