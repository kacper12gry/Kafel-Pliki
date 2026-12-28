#pragma once

#include "screen.h"

#include <QColor>
#include <QFont>
#include <QHash>
#include <QImage>
#include <QRawFont>

class QPainter;

// Rysuje wiersze ekranu na obrazie, w pikselach monitora. Ramki i bloki z własnych prostokątów – stykają się bez przerw.
class TerminalPainter
{
public:
    struct Look { QColor ink, paper, accent; bool dark = false; };
    struct Marks {                  // co leży na wierszu poza tekstem
        struct Part { int from, to; bool current; };
        int selectFrom = 0, selectTo = 0, linkFrom = 0, linkTo = 0;
        std::vector<Part> found;
        int cursor = -1;            // kolumna
        bool focused = false;
        Screen::Shape shape = Screen::Block;
    };
    void setFont(QFont font, int pixels);
    int cellWidth() const { return m_w; }
    int cellHeight() const { return m_h; }
    void setLook(const Look &l) { m_look = l; }
    const Look &look() const { return m_look; }
    void row(QPainter &p, const Screen &s, const Line &line, int cols, QPoint at, const Marks &marks);
    void text(QPainter &p, const QString &t, QPoint at, QColor ink);         // podgląd z metody wprowadzania
    QRgb color(quint32 c, bool background) const;
    static bool drawn(char32_t c);  // znak rysowany tutaj, a nie z czcionki
    QRgb readable(QRgb ink, QRgb paper);
private:
    void glyph(QPainter &p, const QString &t, QRect r, int face);
    static void box(QPainter &p, char32_t c, QRect r, QColor ink, int thin);
    QFont m_fonts[4];
    QRawFont m_raw[4];
    QHash<char32_t, quint32> m_index[4];
    QHash<quint64, QRgb> m_readable;
    int m_w = 8, m_h = 16, m_ascent = 12;
    Look m_look;
};
