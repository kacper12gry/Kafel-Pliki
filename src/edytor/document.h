#pragma once

#include "highlighter.h"
#include "textfile.h"

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>

class QQuickTextDocument;
class QTextDocument;

// Jeden otwarty tekst. Sam tekst trzyma pole TextEdit w oknie (attach), razem z cofaniem.
class Document : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path NOTIFY changed)                        // "" – jeszcze niezapisany
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(bool modified READ modified NOTIFY changed)
    Q_PROPERTY(bool stale READ stale NOTIFY changed)                         // zmieniony albo usunięty przez inny program
    Q_PROPERTY(bool missing READ missing NOTIFY changed)
    Q_PROPERTY(QString encoding READ encoding WRITE setEncoding NOTIFY changed)
    Q_PROPERTY(bool crlf READ crlf WRITE setCrlf NOTIFY changed)
    Q_PROPERTY(bool exact READ exact NOTIFY changed)                         // false: zapis ujednolici końce wierszy
    Q_PROPERTY(bool recovered READ recovered NOTIFY changed)                 // odzyskany po awarii
    Q_PROPERTY(bool spaces READ spaces NOTIFY changed)                       // wcięcia spacjami
public:
    explicit Document(QObject *parent = nullptr);
    ~Document() override;

    QString open(const QString &path);                      // "" albo błąd; nieistniejący plik – pusty tekst do zapisania pod tą nazwą
    void recover(const QVariantMap &draft);
    QVariantMap draft() const;                              // to, co trzeba do odzyskania

    QString path() const { return m_path; }
    QString name() const;
    int number = 0;                                         // „Bez nazwy 2”
    bool modified() const;
    bool stale() const { return m_stale; }
    bool missing() const { return m_missing; }
    QString encoding() const { return m_look.encoding; }
    void setEncoding(const QString &e);
    bool crlf() const { return m_look.crlf; }
    void setCrlf(bool on);
    bool exact() const { return m_exact; }
    bool recovered() const { return m_recovered; }
    bool spaces() const { return m_unit != QLatin1String("\t"); }
    QString text() const;

    Q_INVOKABLE void attach(QQuickTextDocument *doc);
    Q_INVOKABLE void setColors(const QColor &comment, const QColor &string, const QColor &number, const QColor &keyword, const QColor &found);
    // { ok, error, strange, stale } – strange: znak, którego nie ma w tym kodowaniu; stale: na dysku jest nowsza treść (force nadpisuje)
    Q_INVOKABLE QVariantMap save(bool force = false);
    Q_INVOKABLE QVariantMap saveAs(const QString &path);
    Q_INVOKABLE QString reload(const QString &encoding = {});       // encoding: odczytaj jako
    Q_INVOKABLE void check();                               // czy inny program nie zmienił pliku; niezmieniany tutaj wczytuje się sam

    // szukanie; pozycje w znakach. { start, end } albo {} – po ostatnim wraca na początek
    Q_INVOKABLE QVariantMap find(const QString &what, int from, bool back, bool matchCase);
    Q_INVOKABLE void replace(int start, int end, const QString &with);       // jedno cofnięcie
    Q_INVOKABLE int count(const QString &what, bool matchCase) const;
    Q_INVOKABLE int replaceAll(const QString &what, const QString &with, bool matchCase);        // jedno cofnięcie
    Q_INVOKABLE void highlight(const QString &what, bool matchCase);
    Q_INVOKABLE QVariantMap place(int position) const;      // { line, column } od 1
    Q_INVOKABLE int lineStart(int line) const;
    Q_INVOKABLE int lines() const;
    Q_INVOKABLE QString newLine(int position) const;        // koniec wiersza z wcięciem takim jak w bieżącym
    Q_INVOKABLE QString unit() const { return m_unit; }
    Q_INVOKABLE QVariantMap shift(int start, int end, bool out);     // wcięcie zaznaczonych wierszy; { start, end }

signals:
    void changed();
    void edited();                                          // treść inna niż zapisany szkic
    void reloading();                                       // zaraz podmieni się cały tekst (kursor wróci na początek)
    void reloaded();

private:
    void put(const QString &text);
    void took(const TextFile::Loaded &l);
    QVariantMap write(const QString &path);
    QList<qsizetype> places(const QString &what, bool matchCase) const;
    static QRegularExpression pattern(const QString &what, bool matchCase);
    QPointer<QTextDocument> m_doc;
    QPointer<Highlighter> m_paint;
    QList<QColor> m_colors;
    QString m_path, m_forced, m_initial, m_unit = QStringLiteral("    ");
    TextFile::Look m_look, m_savedLook;
    TextFile::Stamp m_stamp;
    bool m_exact = true, m_stale = false, m_missing = false, m_recovered = false;
};
