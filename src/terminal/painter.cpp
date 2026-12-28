#include "painter.h"

#include <QFontMetricsF>
#include <QGlyphRun>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

static constexpr QRgb darkColors[16] = { 0x3a3a44, 0xff7a6e, 0x6ccb5f, 0xe8c547, 0x6fa8ff, 0xc792ea, 0x5fd0d0, 0xd6d6dc,
                                         0x7f7f8c, 0xff9d94, 0x93e088, 0xffe27a, 0x9cc4ff, 0xddb3f5, 0x92e6e6, 0xffffff };
static constexpr QRgb lightColors[16] = { 0x1b1b1f, 0xb3261e, 0x0f7b0f, 0x8a5a00, 0x1f5fbf, 0x7b2fa8, 0x0b7285, 0xd6d6dc,
                                          0x5f5f69, 0xd13438, 0x168a16, 0xa06a00, 0x2f74d8, 0x9445c4, 0x1587a0, 0xffffff };

QRgb TerminalPainter::color(quint32 c, bool background) const
{
    if (c & Cell::Rgb) return 0xff000000 | (c & 0xffffff);
    if (!(c & Cell::Indexed)) return (background ? m_look.paper : m_look.ink).rgb();
    const int n = c & 255;
    if (n < 16) return 0xff000000 | (m_look.dark ? darkColors : lightColors)[n];
    if (n >= 232) { const int v = 8 + (n - 232) * 10; return qRgb(v, v, v); }
    const auto part = [](int v) { return v ? 55 + 40 * v : 0; };
    return qRgb(part((n - 16) / 36), part((n - 16) / 6 % 6), part((n - 16) % 6));
}

static qreal light(QRgb c)                         // jasność względna (WCAG)
{
    const auto part = [](int v) { const qreal x = v / 255.0; return x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
    return 0.2126 * part(qRed(c)) + 0.7152 * part(qGreen(c)) + 0.0722 * part(qBlue(c));
}
static qreal contrast(QRgb a, QRgb b) { const qreal x = light(a), y = light(b); return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05); }

// Programy dobierają szesnaście kolorów do czarnego tła. Tekst, który zlałby się z tłem, przesuwa się ku bieli albo czerni.
QRgb TerminalPainter::readable(QRgb ink, QRgb paper)
{
    if (ink == paper) return ink;                               // ukryty celowo
    const quint64 key = quint64(ink) << 32 | paper;
    if (const auto it = m_readable.constFind(key); it != m_readable.constEnd()) return *it;
    const QRgb goal = contrast(0xffffffff, paper) > contrast(0xff000000, paper) ? 0xffffffff : 0xff000000;
    QRgb out = ink;
    for (int i = 1; i <= 10 && contrast(out, paper) < 4; ++i) {
        const auto mix = [i](int a, int b) { return (a * (10 - i) + b * i) / 10; };
        out = qRgb(mix(qRed(ink), qRed(goal)), mix(qGreen(ink), qGreen(goal)), mix(qBlue(ink), qBlue(goal)));
    }
    if (m_readable.size() > 5000) m_readable.clear();
    m_readable.insert(key, out);
    return out;
}

void TerminalPainter::setFont(QFont font, int pixels)
{
    font.setPixelSize(qMax(4, pixels));
    font.setKerning(false);
    for (int i = 0; i < 4; ++i) {
        m_fonts[i] = font;
        m_fonts[i].setBold(i & 1);
        m_fonts[i].setItalic(i & 2);
        m_raw[i] = QRawFont::fromFont(m_fonts[i]);
        m_index[i].clear();
    }
    const QFontMetricsF m(m_fonts[0]);
    m_w = qMax(1, qRound(m.horizontalAdvance(QLatin1Char('0'))));
    m_ascent = int(std::ceil(m.ascent()));
    m_h = qMax(1, m_ascent + int(std::ceil(m.descent())));
}

void TerminalPainter::text(QPainter &p, const QString &t, QPoint at, QColor ink)
{
    p.setFont(m_fonts[0]);
    p.setPen(ink);
    p.drawText(at.x(), at.y() + m_ascent, t);
}

void TerminalPainter::glyph(QPainter &p, const QString &t, QRect r, int face)
{
    // Bez tego znaku w czcionce albo ze znakami łączącymi: Qt dobiera inną; za szeroki zwęża się do swojego pola
    const QFontMetricsF m(m_fonts[face]);
    const qreal w = m.horizontalAdvance(t);
    p.save();
    p.setClipRect(r, Qt::IntersectClip);
    p.setFont(m_fonts[face]);
    p.translate(r.x(), r.y() + m_ascent);
    if (w > r.width() + 1) { const qreal k = r.width() / w; p.setRenderHint(QPainter::SmoothPixmapTransform); p.scale(k, k); }
    else p.translate((r.width() - w) / 2, 0);
    p.drawText(QPointF(0, 0), t);
    p.restore();
}

void TerminalPainter::row(QPainter &p, const Screen &s, const Line &line, int cols, QPoint at, const Marks &marks)
{
    const int count = int(line.cells.size());
    const Cell none;
    const auto cell = [&](int x) -> const Cell & { return x < count ? line.cells[x] : none; };
    const auto selected = [&](int x) { return x >= marks.selectFrom && x < marks.selectTo; };
    std::vector<QRgb> ink(cols), paper(cols);
    for (int x = 0; x < cols; ++x) {
        const Cell &c = cell(x);
        QRgb fg = color(c.fg, false), bg = color(c.bg, true);
        if (bool(c.attr & Cell::Inverse) != s.reverseScreen) std::swap(fg, bg);
        // kolory podane wprost (24 bity) i strzałki stykające się z sąsiednim tłem zostają, jakie są
        const bool shape = drawn(c.ch) || (c.ch >= 0xe0a0 && c.ch < 0xe100);
        if (!shape && !(c.fg & c.bg & Cell::Rgb)) fg = readable(fg, bg);
        if (c.attr & Cell::Faint) fg = qRgb((qRed(fg) * 3 + qRed(bg) * 2) / 5, (qGreen(fg) * 3 + qGreen(bg) * 2) / 5, (qBlue(fg) * 3 + qBlue(bg) * 2) / 5);
        if (c.attr & Cell::Hidden) fg = bg;
        for (const auto &f : marks.found) if (x >= f.from && x < f.to) { bg = f.current ? qRgb(255, 150, 50) : qRgb(252, 225, 0); fg = qRgb(0, 0, 0); }
        if (selected(x)) { bg = m_look.accent.rgb(); fg = qRgb(255, 255, 255); }
        ink[x] = fg; paper[x] = bg;
    }
    const int cursorWidth = marks.cursor >= 0 && cell(marks.cursor).attr & Cell::Wide ? 2 : 1;
    const bool block = marks.cursor >= 0 && marks.focused && marks.shape == Screen::Block;
    if (block) for (int x = marks.cursor; x < qMin(cols, marks.cursor + cursorWidth); ++x) std::swap(ink[x], paper[x]);

    for (int x = 0, from = 0; x <= cols; ++x)
        if (x == cols || paper[x] != paper[from]) { if (x > from) p.fillRect(at.x() + from * m_w, at.y(), (x - from) * m_w, m_h, QColor::fromRgb(paper[from])); from = x; }

    const int thin = qMax(1, qRound(m_h / 16.0));
    QList<quint32> glyphs;
    QList<QPointF> places;
    int face = 0;
    QRgb pen = 0;
    const auto flush = [&] {
        if (glyphs.isEmpty()) return;
        QGlyphRun run;
        run.setRawFont(m_raw[face]);
        run.setGlyphIndexes(glyphs);
        run.setPositions(places);
        p.setPen(QColor::fromRgb(pen));
        p.drawGlyphRun(QPointF(0, 0), run);
        glyphs.clear(); places.clear();
    };
    for (int x = 0; x < qMin(cols, count); ++x) {
        const Cell &c = line.cells[x];
        if (!c.ch || c.ch == ' ' || c.attr & Cell::Tail) continue;
        const int f = (c.attr & Cell::Bold ? 1 : 0) | (c.attr & Cell::Italic ? 2 : 0);
        const QRect r(at.x() + x * m_w, at.y(), (c.attr & Cell::Wide ? 2 : 1) * m_w, m_h);
        if (drawn(c.ch)) { box(p, c.ch, r, QColor::fromRgb(ink[x]), thin); continue; }
        quint32 index = 0;
        if (!(c.ch & Cell::Cluster)) {
            auto it = m_index[f].constFind(c.ch);
            if (it == m_index[f].constEnd()) {
                const QList<quint32> g = m_raw[f].glyphIndexesForString(QString::fromUcs4(&c.ch, 1));
                it = m_index[f].insert(c.ch, g.size() == 1 ? g[0] : 0);
            }
            index = *it;
        }
        if (!index) { p.setPen(QColor::fromRgb(ink[x])); glyph(p, s.cellText(c), r, f); continue; }
        if (f != face || ink[x] != pen) { flush(); face = f; pen = ink[x]; }
        glyphs << index;
        places << QPointF(r.x(), r.y() + m_ascent);
    }
    flush();

    for (int x = 0; x < cols; ++x) {
        const Cell &c = cell(x);
        const bool link = x >= marks.linkFrom && x < marks.linkTo;
        if (!(c.attr & (Cell::Underline | Cell::Strike)) && !link) continue;
        const QColor col = QColor::fromRgb(ink[x]);
        const int l = at.x() + x * m_w, y = qMin(at.y() + m_h - thin, at.y() + m_ascent + thin);
        if (c.attr & Cell::Strike) p.fillRect(l, at.y() + m_ascent * 2 / 3, m_w, thin, col);
        if (c.attr & Cell::Curly) for (int i = 0; i < m_w; ++i) p.fillRect(l + i, y - thin + ((x * m_w + i) / qMax(2, thin * 2) % 2 ? thin : 0), 1, thin, col);
        else if (c.attr & Cell::Underline || link) p.fillRect(l, y, m_w, thin, col);
        if (c.attr & Cell::DoubleLine) p.fillRect(l, y - 2 * thin, m_w, thin, col);
    }
    if (marks.cursor >= 0 && !block) {
        const QRect r(at.x() + marks.cursor * m_w, at.y(), cursorWidth * m_w, m_h);
        const QColor c = m_look.ink;
        if (marks.shape == Screen::Bar && marks.focused) p.fillRect(r.x(), r.y(), 2 * thin, m_h, c);
        else if (marks.shape == Screen::UnderlineShape && marks.focused) p.fillRect(r.x(), r.bottom() + 1 - 2 * thin, r.width(), 2 * thin, c);
        else {                                                  // okno bez fokusu: sama ramka
            p.fillRect(r.x(), r.y(), r.width(), thin, c); p.fillRect(r.x(), r.bottom() + 1 - thin, r.width(), thin, c);
            p.fillRect(r.x(), r.y(), thin, m_h, c); p.fillRect(r.right() + 1 - thin, r.y(), thin, m_h, c);
        }
    }
}

// ---- ramki U+2500 i bloki U+2580. Ramiona: lewo, góra, prawo, dół; 1 cienkie, 2 grube, 3 podwójne, 0 brak
static const char *arms(char32_t c)
{
    static const char table[128][5] = {
        "1010", "2020", "0101", "0202", "", "", "", "", "", "", "", "", "0011", "0021", "0012", "0022",
        "1001", "2001", "1002", "2002", "0110", "0120", "0210", "0220", "1100", "2100", "1200", "2200", "0111", "0121", "0211", "0112",
        "0212", "0221", "0122", "0222", "1101", "2101", "1201", "1102", "1202", "2201", "2102", "2202", "1011", "2011", "1021", "2021",
        "1012", "2012", "1022", "2022", "1110", "2110", "1120", "2120", "1210", "2210", "1220", "2220", "1111", "2111", "1121", "2121",
        "1211", "1112", "1212", "2211", "1221", "2112", "1122", "2221", "2122", "2212", "1222", "2222", "", "", "", "",
        "3030", "0303", "0031", "0013", "0033", "3001", "1003", "3003", "0130", "0310", "0330", "3100", "1300", "3300", "0131", "0313",
        "0333", "3101", "1303", "3303", "3031", "1013", "3033", "3130", "1310", "3330", "3131", "1313", "3333", "a", "b", "c",
        "d", "", "", "", "1000", "0100", "0010", "0001", "2000", "0200", "0020", "0002", "1020", "0102", "2010", "0201" };
    return table[c - 0x2500];
}

bool TerminalPainter::drawn(char32_t c)
{
    return (c >= 0x2500 && c < 0x2580 && *arms(c)) || (c >= 0x2580 && c < 0x25a0);
}

void TerminalPainter::box(QPainter &p, char32_t c, QRect r, QColor ink, int thin)
{
    const int w = r.width(), h = r.height();
    if (c >= 0x2580) {
        const auto fill = [&](int x1, int y1, int x2, int y2) { p.fillRect(r.x() + x1, r.y() + y1, x2 - x1, y2 - y1, ink); };
        const int n = int(c - 0x2580);
        if (n == 0) fill(0, 0, w, h / 2);
        else if (n <= 8) fill(0, h - qRound(h * n / 8.0), w, h);
        else if (n <= 15) fill(0, 0, qMax(1, qRound(w * (16 - n) / 8.0)), h);
        else if (n == 16) fill(w / 2, 0, w, h);
        else if (n <= 19) { ink.setAlphaF(float(n - 16) / 4); fill(0, 0, w, h); }
        else if (n == 20) fill(0, 0, w, qMax(1, h / 8));
        else if (n == 21) fill(w - qMax(1, w / 8), 0, w, h);
        else {
            static constexpr int quarters[] = { 4, 8, 1, 13, 9, 7, 11, 2, 6, 14 };       // lewa góra, prawa góra, lewy dół, prawy dół
            const int q = quarters[n - 22];
            if (q & 1) fill(0, 0, w / 2, h / 2);
            if (q & 2) fill(w / 2, 0, w, h / 2);
            if (q & 4) fill(0, h / 2, w / 2, h);
            if (q & 8) fill(w / 2, h / 2, w, h);
        }
        return;
    }
    const char *a = arms(c);
    const int x0 = (w - thin) / 2, y0 = (h - thin) / 2;         // lewa górna krawędź cienkiej kreski na środku
    if (a[0] >= 'a') {                                          // zaokrąglone rogi ╭ ╮ ╯ ╰
        const bool right = a[0] == 'a' || a[0] == 'd', down = a[0] == 'a' || a[0] == 'b';
        const qreal cx = r.x() + x0 + thin / 2.0, cy = r.y() + y0 + thin / 2.0, k = qMin(w, h) / 2.0;
        QPainterPath path(QPointF(cx, down ? r.y() + h : r.y()));
        path.lineTo(cx, cy + (down ? k : -k));
        path.quadTo(cx, cy, cx + (right ? k : -k), cy);
        path.lineTo(right ? r.x() + w : r.x(), cy);
        p.save();
        p.setClipRect(r, Qt::IntersectClip);
        p.setRenderHint(QPainter::Antialiasing);
        p.strokePath(path, QPen(ink, thin, Qt::SolidLine, Qt::FlatCap));
        p.restore();
        return;
    }
    const int gap = 2 * thin;                                   // odsunięcie kresek podwójnych od środka
    int most = 0;                                               // połowa najgrubszej kreski: w rogu nie zostaje dziura
    for (int i = 0; i < 4; ++i) most = qMax(most, a[i] == '2' ? thin : 0);
    for (int i = 0; i < 4; ++i) {
        const int kind = a[i] - '0';
        if (!kind) continue;
        const bool flat = i % 2 == 0, ahead = i >= 2;           // ahead: w prawo albo w dół
        const int before = a[(i + 1) % 4 & 1 ? 1 : 0] - '0', after = a[(i + 1) % 4 & 1 ? 3 : 2] - '0', across = a[(i + 2) % 4] - '0';     // ramiona w poprzek: góra/dół albo lewo/prawo
        const int length = flat ? w : h, mid = flat ? x0 : y0, side = flat ? y0 : x0;
        const auto stroke = [&](int offset, int start, int thick) {      // start: ile od środka (ujemne: za środek)
            const int from = ahead ? mid + start : 0, to = ahead ? length : mid + thin - start;
            const int s = side + offset - (thick - thin) / 2;
            if (to <= from) return;
            if (flat) p.fillRect(r.x() + from, r.y() + s, to - from, thick, ink);
            else p.fillRect(r.x() + s, r.y() + from, thick, to - from, ink);
        };
        if (kind == 3) {
            for (const int o : { -gap, gap }) {
                const int near = o < 0 ? before : after, far = o < 0 ? after : before;
                stroke(o, near == 3 ? gap : far == 3 ? -gap : 0, thin);
            }
        } else if (before == 3 || after == 3) stroke(0, before == 3 && after == 3 ? (across ? 0 : gap) : -gap, thin);
        else stroke(0, -most, kind == 2 ? 3 * thin : thin);
    }
}
