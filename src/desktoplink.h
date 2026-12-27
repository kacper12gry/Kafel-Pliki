#pragma once

#include <QByteArray>
#include <QObject>
#include <QVariantMap>

class QSocketNotifier;

// Rozmowa okna pulpitu (kafel-pliki --desktop) z Kaflem, który je uruchomił: wiersze JSON na standardowym wejściu i wyjściu.
//   do Kafla:  { menu: { x, y, empty, items: [{ n, label, icon, app, enabled, checked, danger, separator, header }] } } – menu rysuje Kafel,
//              bo okno pulpitu leży pod innymi; { front: bool } – pytanie na pulpicie ma wyjść nad okna
//   od Kafla:  { pick: n } – wybrana pozycja menu; { covered: bool } – na pulpicie stoją okna
// Koniec wejścia = Kafla już nie ma.
class DesktopLink : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool covered READ covered NOTIFY coveredChanged)
public:
    using QObject::QObject;
    void start();
    bool active() const { return m_in != nullptr; }
    bool covered() const { return m_covered; }
    Q_INVOKABLE void send(const QVariantMap &message);

signals:
    void activeChanged();
    void coveredChanged();
    void picked(int n);
    void closed();

private:
    void read();
    QSocketNotifier *m_in = nullptr;
    QByteArray m_buffer;
    bool m_covered = false;
};
