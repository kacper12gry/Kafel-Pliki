#include "screen.h"

#include <QRegularExpression>
#include <QUrl>

#include <algorithm>
#include <wchar.h>

static constexpr int MaxArgs = 32, MaxString = 8192, MaxTable = 60000;

Screen::Screen(int cols, int rows, int maxHistory) : m_cols(qMax(2, cols)), m_rows(qMax(1, rows)), m_max(maxHistory) { reset(); }

Line Screen::emptyLine(int cols) const { return { std::vector<Cell>(cols < 0 ? m_cols : cols, eraser()), false }; }

const Line &Screen::line(qint64 n) const
{
    static const Line none;
    if (n < m_dropped || n >= endLine()) return none;
    n -= m_dropped;
    return n < qint64(m_history.size()) ? m_history[n] : m_lines[n - m_history.size()];
}

void Screen::reset()
{
    m_pen = {};
    if (m_alt) { m_alt = false; m_main.clear(); }
    m_lines.assign(m_rows, emptyLine());
    m_x = m_y = m_top = 0;
    m_bottom = m_rows - 1;
    m_wrapNext = m_origin = m_insert = m_newLine = false;
    m_autowrap = true;
    m_graphics[0] = m_graphics[1] = false;
    m_shift = 0;
    m_saved = m_savedMain = {};
    m_tabs.assign(m_cols, false);
    for (int i = 0; i < m_cols; i += 8) m_tabs[i] = true;
    cursorVisible = wheelKeys = true;
    cursorBlink = appCursor = bracketedPaste = focusEvents = sgrMouse = reverseScreen = synced = false;
    cursorShape = Block;
    mouse = NoMouse;
}

void Screen::clearHistory()
{
    m_dropped += qint64(m_history.size());
    m_history.clear();
}

void Screen::trimHistory()
{
    while (int(m_history.size()) > m_max) { m_history.pop_front(); ++m_dropped; }
}

// ---- strumień: UTF-8 → znaki → stany (jak w VT500, bez 8-bitowych C1, których w UTF-8 nikt nie wysyła)
void Screen::feed(const char *data, qsizetype n)
{
    for (const char *end = data + n; data < end; ++data) {
        const uchar b = uchar(*data);
        // CAN, SUB i ESC przerywają wszystko; koniec napisu (ESC \) obsługują OscEnd i IgnoreEnd
        if (b < 0x80 && m_need) { m_need = 0; if (m_state == Ground) put(0xfffd); }
        if (b == 0x18 || b == 0x1a) { m_state = Ground; continue; }
        if (b == 0x1b) {
            if (m_state == Osc) m_state = OscEnd;
            else if (m_state == Ignore) m_state = IgnoreEnd;
            else { m_state = Escape; m_middle = 0; }
            continue;
        }
        switch (m_state) {
        case Ground:
            if (b < 0x20) control(b);
            else if (b < 0x7f) put(b);
            else if (b == 0x7f) break;
            else if (b < 0xc0) {
                if (!m_need) { put(0xfffd); break; }
                m_code = m_code << 6 | (b & 0x3f);
                if (--m_need) break;
                if (m_code < m_least || m_code > 0x10ffff || (m_code >= 0xd800 && m_code < 0xe000)) put(0xfffd);
                else if (m_code >= 0xa0) put(m_code);
            } else {
                if (m_need) put(0xfffd);
                if (b >= 0xf8) { m_need = 0; put(0xfffd); break; }
                m_need = b >= 0xf0 ? 3 : b >= 0xe0 ? 2 : 1;
                m_code = b & (0x3f >> m_need);
                m_least = m_need == 1 ? 0x80 : m_need == 2 ? 0x800 : 0x10000;
            }
            break;
        case OscEnd:
        case IgnoreEnd:
            if (m_state == OscEnd) osc();
            m_state = Ground;
            if (b == '\\') break;
            m_middle = 0;
            [[fallthrough]];
        case Escape:
            if (b < 0x20) { control(b); break; }
            if (b == '[') { m_state = Csi; m_args.assign(1, 0); m_sub.assign(1, false); m_prefix = m_middle = 0; }
            else if (b == ']') { m_state = Osc; m_string.clear(); }
            else if (b == 'P' || b == 'X' || b == '^' || b == '_') m_state = Ignore;
            else if (b < 0x30) { m_middle = char(b); m_state = EscapeMore; }
            else { m_state = Ground; escape(char(b)); }
            break;
        case EscapeMore:
            if (b < 0x20) control(b);
            else if (b >= 0x30) { m_state = Ground; escape(char(b)); }
            break;
        case Csi:
            if (b < 0x20) control(b);
            else if (b >= '0' && b <= '9') { if (m_args.back() < 100000) m_args.back() = m_args.back() * 10 + (b - '0'); }
            else if (b == ';' || b == ':') { if (m_args.size() >= MaxArgs) m_state = CsiIgnore; else { m_args.push_back(0); m_sub.push_back(b == ':'); } }
            else if (b >= '<' && b <= '?') m_prefix = char(b);
            else if (b < 0x30) m_middle = char(b);
            else if (b < 0x7f) { m_state = Ground; csi(char(b)); }
            else if (b >= 0x80) m_state = Ground;
            break;
        case CsiIgnore:
            if (b >= 0x40) m_state = Ground;
            break;
        case Osc:
            if (b == 7) { m_state = Ground; osc(); }
            else if (b >= 0x20 && m_string.size() < MaxString) m_string += char(b);
            break;
        case Ignore:
            break;
        }
    }
}

void Screen::control(uchar c)
{
    switch (c) {
    case 7: if (bell) bell(); break;
    case 8: if (m_x > 0) --m_x; m_wrapNext = false; break;
    case 9: { m_wrapNext = false; int x = m_x + 1; while (x < m_cols - 1 && !m_tabs[x]) ++x; m_x = qMin(x, m_cols - 1); break; }
    case 10: case 11: case 12: lineFeed(); if (m_newLine) m_x = 0; break;
    case 13: m_x = 0; m_wrapNext = false; break;
    case 14: m_shift = 1; break;
    case 15: m_shift = 0; break;
    }
}

void Screen::clearPair(int y, int x)
{
    auto &c = m_lines[y].cells;
    if (x < 0 || x >= m_cols) return;
    if (c[x].attr & Cell::Tail && x > 0) { c[x - 1].ch = 0; c[x - 1].attr &= ~Cell::Wide; }
    if (c[x].attr & Cell::Wide && x + 1 < m_cols) { c[x + 1].ch = 0; c[x + 1].attr &= ~Cell::Tail; }
}

void Screen::put(char32_t c)
{
    if (m_graphics[m_shift] && c >= 0x5f && c <= 0x7e) {
        static constexpr char32_t lines[] = U" ◆▒␉␌␍␊°±␤␋┘┐┌└┼⎺⎻─⎼⎽├┤┴┬│≤≥π≠£·";
        c = lines[c - 0x5f];
    }
    const int w = c < 0x7f ? 1 : wcwidth(wchar_t(c));
    if (w == 0) { combine(c); return; }
    const int width = w == 2 ? 2 : 1;                           // -1: nieznany glibc, zajmuje jedno pole
    if (m_wrapNext || m_x + width > m_cols) {
        if (m_autowrap) {
            m_lines[m_y].wrapped = true;
            lineFeed();
            m_x = 0;
        } else m_x = m_cols - width;
        m_wrapNext = false;
    }
    auto &cells = m_lines[m_y].cells;
    if (m_insert) {
        if (cells[m_x].attr & Cell::Tail) clearPair(m_y, m_x);
        clearPair(m_y, m_cols - width);
        cells.insert(cells.begin() + m_x, width, eraser());
        cells.resize(m_cols);
    }
    clearPair(m_y, m_x);
    if (width == 2) clearPair(m_y, m_x + 1);
    Cell cell = m_pen;
    cell.ch = c;
    if (width == 2) {
        cell.attr |= Cell::Wide;
        cells[m_x] = cell;
        cell.ch = 0;
        cell.attr = (cell.attr & ~Cell::Wide) | Cell::Tail;
        cells[m_x + 1] = cell;
    } else cells[m_x] = cell;
    m_last = c;
    m_x += width;
    if (m_x >= m_cols) { m_x = m_cols - 1; m_wrapNext = true; }
}

void Screen::combine(char32_t c)
{
    int x = m_wrapNext ? m_x : m_x - 1;
    if (x < 0) return;
    auto &cells = m_lines[m_y].cells;
    if (cells[x].attr & Cell::Tail && x > 0) --x;
    if (!cells[x].ch) return;
    const QString s = cellText(cells[x]) + QString::fromUcs4(&c, 1);
    if (s.size() > 32) return;
    int id = m_clusterIds.value(s, -1);
    if (id < 0) {
        if (m_clusters.size() >= MaxTable) return;
        id = int(m_clusters.size());
        m_clusters << s;
        m_clusterIds.insert(s, id);
    }
    cells[x].ch = Cell::Cluster | quint32(id);
}

QString Screen::cellText(const Cell &c) const
{
    if (c.ch & Cell::Cluster) return m_clusters.value(int(c.ch & ~Cell::Cluster));
    return c.ch ? QString::fromUcs4(&c.ch, 1) : QStringLiteral(" ");
}

// ---- ruch i przewijanie
void Screen::moveTo(int x, int y)
{
    const int top = m_origin ? m_top : 0, bottom = m_origin ? m_bottom : m_rows - 1;
    m_x = qBound(0, x, m_cols - 1);
    m_y = qBound(top, y + top, bottom);
    m_wrapNext = false;
}

void Screen::lineFeed()
{
    m_wrapNext = false;
    if (m_y == m_bottom) scrollUp(m_top, m_bottom, 1);
    else if (m_y < m_rows - 1) ++m_y;
}

void Screen::reverseFeed()
{
    m_wrapNext = false;
    if (m_y == m_top) scrollDown(m_top, m_bottom, 1);
    else if (m_y > 0) --m_y;
}

void Screen::scrollUp(int top, int bottom, int n)
{
    n = qBound(0, n, bottom - top + 1);
    for (int i = 0; i < n; ++i) {
        Line &l = m_lines[top + i];
        if (top == 0 && !m_alt && m_max > 0) {
            if (!l.wrapped) while (!l.cells.empty() && l.cells.back().blank()) l.cells.pop_back();
            l.cells.shrink_to_fit();
            m_history.push_back(std::move(l));
        }
        l = emptyLine();
    }
    std::rotate(m_lines.begin() + top, m_lines.begin() + top + n, m_lines.begin() + bottom + 1);
    trimHistory();
}

void Screen::scrollDown(int top, int bottom, int n)
{
    n = qBound(0, n, bottom - top + 1);
    std::rotate(m_lines.begin() + top, m_lines.begin() + bottom + 1 - n, m_lines.begin() + bottom + 1);
    for (int i = 0; i < n; ++i) m_lines[top + i] = emptyLine();
}

void Screen::erase(int y, int from, int to)
{
    from = qBound(0, from, m_cols); to = qBound(from, to, m_cols);
    if (from == to) return;
    clearPair(y, from);
    clearPair(y, to - 1);
    std::fill(m_lines[y].cells.begin() + from, m_lines[y].cells.begin() + to, eraser());
    if (to == m_cols) m_lines[y].wrapped = false;
}

void Screen::restore()
{
    m_origin = m_saved.origin;
    m_pen = m_saved.pen;
    m_x = qMin(m_saved.x, m_cols - 1); m_y = qMin(m_saved.y, m_rows - 1);
    m_wrapNext = m_saved.wrapNext && m_x == m_cols - 1;
    m_graphics[0] = m_saved.graphics[0]; m_graphics[1] = m_saved.graphics[1];
    m_shift = m_saved.shift;
}

void Screen::useAlternate(bool on)
{
    if (on == m_alt) return;
    std::swap(m_saved, m_savedMain);                            // każdy ekran ma własne ESC 7
    if (on) { m_main = std::move(m_lines); m_lines.assign(m_rows, emptyLine()); }
    else { m_lines = std::move(m_main); m_main.clear(); }
    m_alt = on;
    m_wrapNext = false;
}

// ---- sekwencje
void Screen::escape(char c)
{
    if (m_middle == '(' || m_middle == ')') { m_graphics[m_middle == ')'] = c == '0'; return; }
    if (m_middle == '#' && c == '8') {                          // DECALN
        Cell e; e.ch = 'E';
        m_top = 0; m_bottom = m_rows - 1; m_x = m_y = 0; m_wrapNext = false;
        for (Line &l : m_lines) { l.cells.assign(m_cols, e); l.wrapped = false; }
        return;
    }
    if (m_middle) return;
    switch (c) {
    case '7': save(); break;
    case '8': restore(); break;
    case 'D': lineFeed(); break;
    case 'E': lineFeed(); m_x = 0; break;
    case 'H': m_tabs[m_x] = true; break;
    case 'M': reverseFeed(); break;
    case 'Z': answer("\x1b[?62;22c"); break;
    case 'c': reset(); break;
    }
}

void Screen::csi(char c)
{
    if (m_middle == '!' && c == 'p') {                          // DECSTR
        m_pen = {}; m_origin = m_insert = false; m_autowrap = cursorVisible = true; appCursor = false;
        m_top = 0; m_bottom = m_rows - 1; m_graphics[0] = m_graphics[1] = false; m_shift = 0; m_saved = {};
        return;
    }
    if (m_middle == '$' && c == 'p') {
        const int n = m_args[0];
        const bool dec = m_prefix == '?';
        const int state = dec ? modeState(n) : n == 4 ? (m_insert ? 1 : 2) : n == 20 ? (m_newLine ? 1 : 2) : 0;
        answer("\x1b[" + QByteArray(dec ? "?" : "") + QByteArray::number(n) + ';' + QByteArray::number(state) + "$y");
        return;
    }
    if (m_middle == ' ' && c == 'q') {
        const int n = m_args[0];
        cursorShape = n <= 2 ? Block : n <= 4 ? UnderlineShape : Bar;
        cursorBlink = n > 0 && n % 2 == 1;
        return;
    }
    if (m_middle) return;
    if (m_prefix == '?') {
        if (c == 'h' || c == 'l') for (const int n : std::vector<int>(m_args)) mode(n, c == 'h', true);
        else if (c == 'J' || c == 'K') { m_prefix = 0; csi(c); }
        else if (c == 'n' && m_args[0] == 6) answer("\x1b[?" + QByteArray::number(m_y - (m_origin ? m_top : 0) + 1) + ';' + QByteArray::number(cursorX() + 1) + 'R');
        return;
    }
    if (m_prefix == '>') {
        if (c == 'c') answer("\x1b[>1;600;0c");
        else if (c == 'q') answer("\x1bP>|Kafel Terminal\x1b\\");
        return;
    }
    if (m_prefix) return;

    const int n = arg(0);
    const bool inRegion = m_y >= m_top && m_y <= m_bottom;
    switch (c) {
    case 'A': m_y = qMax(m_y >= m_top ? m_top : 0, m_y - n); m_wrapNext = false; break;
    case 'B': case 'e': m_y = qMin(m_y <= m_bottom ? m_bottom : m_rows - 1, m_y + n); m_wrapNext = false; break;
    case 'C': case 'a': m_x = qMin(m_cols - 1, m_x + n); m_wrapNext = false; break;
    case 'D': m_x = qMax(0, m_x - n); m_wrapNext = false; break;
    case 'E': m_y = qMin(m_y <= m_bottom ? m_bottom : m_rows - 1, m_y + n); m_x = 0; m_wrapNext = false; break;
    case 'F': m_y = qMax(m_y >= m_top ? m_top : 0, m_y - n); m_x = 0; m_wrapNext = false; break;
    case 'G': case '`': m_x = qMin(n, m_cols) - 1; m_wrapNext = false; break;
    case 'H': case 'f': moveTo(arg(1) - 1, n - 1); break;
    case 'd': moveTo(m_x, n - 1); break;
    case 'I': for (int i = 0; i < qMin(n, m_cols); ++i) control(9); break;
    case 'Z': for (int i = 0; i < qMin(n, m_cols); ++i) { int x = m_x - 1; while (x > 0 && !m_tabs[x]) --x; m_x = qMax(0, x); } m_wrapNext = false; break;
    case 'J':
        if (m_args[0] == 0) { erase(m_y, m_x, m_cols); for (int y = m_y + 1; y < m_rows; ++y) erase(y, 0, m_cols); }
        else if (m_args[0] == 1) { for (int y = 0; y < m_y; ++y) erase(y, 0, m_cols); erase(m_y, 0, m_x + 1); }
        else if (m_args[0] == 2) {
            // Ctrl+L w powłoce: to, co było na ekranie, zostaje w historii
            int used = m_rows;
            const auto empty = [&](int y) { const auto &l = m_lines[y].cells; return std::all_of(l.begin(), l.end(), [](const Cell &e) { return e.blank(); }); };
            while (used > 0 && empty(used - 1)) --used;
            if (!m_alt && used) scrollUp(0, m_rows - 1, used);
            for (int y = 0; y < m_rows; ++y) erase(y, 0, m_cols);
        } else if (m_args[0] == 3) clearHistory();
        m_wrapNext = false;
        break;
    case 'K': erase(m_y, m_args[0] == 0 ? m_x : 0, m_args[0] == 1 ? m_x + 1 : m_cols); m_wrapNext = false; break;
    case 'L': if (inRegion) { scrollDown(m_y, m_bottom, n); m_x = 0; m_wrapNext = false; } break;
    case 'M':
        if (inRegion) {
            const int count = qMin(n, m_bottom - m_y + 1);      // usunięte wiersze nie trafiają do historii
            std::rotate(m_lines.begin() + m_y, m_lines.begin() + m_y + count, m_lines.begin() + m_bottom + 1);
            for (int i = 0; i < count; ++i) m_lines[m_bottom - i] = emptyLine();
            m_x = 0; m_wrapNext = false;
        }
        break;
    case '@': case 'P': {
        auto &l = m_lines[m_y].cells;
        const int count = qMin(n, m_cols - m_x);
        if (c == 'P' || l[m_x].attr & Cell::Tail) clearPair(m_y, m_x);
        if (c == '@') { clearPair(m_y, m_cols - count); l.insert(l.begin() + m_x, count, eraser()); l.resize(m_cols); }
        else { clearPair(m_y, m_x + count - 1); l.erase(l.begin() + m_x, l.begin() + m_x + count); l.resize(m_cols, eraser()); }
        m_lines[m_y].wrapped = false;
        m_wrapNext = false;
        break;
    }
    case 'X': erase(m_y, m_x, m_x + qMin(n, m_cols)); m_wrapNext = false; break;
    case 'S': scrollUp(m_top, m_bottom, n); break;
    case 'T': if (m_args.size() == 1) scrollDown(m_top, m_bottom, n); break;
    case 'b': if (m_last) for (int i = 0; i < qMin(n, m_cols * m_rows); ++i) put(m_last); break;
    case 'c': if (m_args[0] == 0) answer("\x1b[?62;22c"); break;
    case 'g': if (m_args[0] == 0) m_tabs[m_x] = false; else if (m_args[0] == 3) m_tabs.assign(m_cols, false); break;
    case 'h': case 'l': for (const int a : std::vector<int>(m_args)) mode(a, c == 'h', false); break;
    case 'm': sgr(); break;
    case 'n':
        if (m_args[0] == 5) answer("\x1b[0n");
        else if (m_args[0] == 6) answer("\x1b[" + QByteArray::number(m_y - (m_origin ? m_top : 0) + 1) + ';' + QByteArray::number(cursorX() + 1) + 'R');
        break;
    case 'r': {
        const int top = n - 1, bottom = qMin(arg(1, m_rows), m_rows) - 1;
        if (top < bottom) { m_top = top; m_bottom = bottom; moveTo(0, 0); }
        break;
    }
    case 's': save(); break;
    case 'u': restore(); break;
    case 't': if (m_args[0] == 18) answer("\x1b[8;" + QByteArray::number(m_rows) + ';' + QByteArray::number(m_cols) + 't'); break;
    }
}

void Screen::mode(int n, bool on, bool dec)
{
    if (!dec) { if (n == 4) m_insert = on; else if (n == 20) m_newLine = on; return; }
    switch (n) {
    case 1: appCursor = on; break;
    case 5: reverseScreen = on; break;
    case 6: m_origin = on; moveTo(0, 0); break;
    case 7: m_autowrap = on; if (!on) m_wrapNext = false; break;
    case 12: cursorBlink = on; break;
    case 25: cursorVisible = on; break;
    case 47: case 1047: useAlternate(on); break;
    case 1048: if (on) save(); else restore(); break;
    case 1049:
        if (on == m_alt) break;
        if (on) { save(); useAlternate(true); }
        else { useAlternate(false); restore(); }
        break;
    case 1000: mouse = on ? Clicks : NoMouse; break;
    case 1002: mouse = on ? Drags : NoMouse; break;
    case 1003: mouse = on ? Moves : NoMouse; break;
    case 1004: focusEvents = on; break;
    case 1006: sgrMouse = on; break;
    case 1007: wheelKeys = on; break;
    case 2004: bracketedPaste = on; break;
    case 2026: synced = on; break;
    }
}

int Screen::modeState(int n) const
{
    const auto s = [](bool on) { return on ? 1 : 2; };
    switch (n) {
    case 1: return s(appCursor);
    case 5: return s(reverseScreen);
    case 6: return s(m_origin);
    case 7: return s(m_autowrap);
    case 12: return s(cursorBlink);
    case 25: return s(cursorVisible);
    case 47: case 1047: case 1049: return s(m_alt);
    case 1000: return s(mouse == Clicks);
    case 1002: return s(mouse == Drags);
    case 1003: return s(mouse == Moves);
    case 1004: return s(focusEvents);
    case 1006: return s(sgrMouse);
    case 1007: return s(wheelKeys);
    case 2004: return s(bracketedPaste);
    case 2026: return s(synced);
    }
    return 0;
}

void Screen::sgr()
{
    const int count = int(m_args.size());
    for (int i = 0; i < count; ++i) {
        const int n = m_args[i];
        int end = i + 1;                                        // podparametry po dwukropku: i+1 … end-1
        while (end < count && m_sub[end]) ++end;
        const auto flag = [this](quint16 f, bool on) { m_pen.attr = on ? m_pen.attr | f : m_pen.attr & ~f; };
        constexpr quint16 lines = Cell::Underline | Cell::DoubleLine | Cell::Curly;
        if (n == 38 || n == 48 || n == 58) {
            quint32 color = 0;
            int next = end;
            const bool sub = end > i + 1;
            const auto at = [&](int k) { return i + k < count ? qBound(0, m_args[i + k], 255) : 0; };
            if (at(1) == 5) { color = Cell::Indexed | quint32(at(2)); if (!sub) next = i + 3; }
            else if (at(1) == 2) {
                const int k = sub && end - i >= 6 ? 3 : 2;      // 38:2::r:g:b ma puste pole przestrzeni barw
                color = Cell::Rgb | quint32(at(k) << 16 | at(k + 1) << 8 | at(k + 2));
                if (!sub) next = i + 5;
            }
            if (n == 38 && color) m_pen.fg = color;
            else if (n == 48 && color) m_pen.bg = color;
            i = qMin(next, count) - 1;
            continue;
        }
        if (n == 0) { const quint16 link = m_pen.link; m_pen = {}; m_pen.link = link; }
        else if (n == 1) flag(Cell::Bold, true);
        else if (n == 2) flag(Cell::Faint, true);
        else if (n == 3) flag(Cell::Italic, true);
        else if (n == 4) {
            const int kind = end > i + 1 ? m_args[i + 1] : 1;
            flag(lines, false);
            if (kind) flag(Cell::Underline | (kind == 2 ? Cell::DoubleLine : kind == 3 ? Cell::Curly : 0), true);
        }
        else if (n == 7) flag(Cell::Inverse, true);
        else if (n == 8) flag(Cell::Hidden, true);
        else if (n == 9) flag(Cell::Strike, true);
        else if (n == 21) { flag(lines, false); flag(Cell::Underline | Cell::DoubleLine, true); }
        else if (n == 22) flag(Cell::Bold | Cell::Faint, false);
        else if (n == 23) flag(Cell::Italic, false);
        else if (n == 24) flag(lines, false);
        else if (n == 27) flag(Cell::Inverse, false);
        else if (n == 28) flag(Cell::Hidden, false);
        else if (n == 29) flag(Cell::Strike, false);
        else if (n >= 30 && n <= 37) m_pen.fg = Cell::Indexed | quint32(n - 30);
        else if (n == 39) m_pen.fg = 0;
        else if (n >= 40 && n <= 47) m_pen.bg = Cell::Indexed | quint32(n - 40);
        else if (n == 49) m_pen.bg = 0;
        else if (n >= 90 && n <= 97) m_pen.fg = Cell::Indexed | quint32(n - 82);
        else if (n >= 100 && n <= 107) m_pen.bg = Cell::Indexed | quint32(n - 92);
        i = end - 1;
    }
}

void Screen::osc()
{
    const qsizetype sep = m_string.indexOf(';');
    const int n = m_string.left(sep < 0 ? m_string.size() : sep).toInt();
    const QByteArray rest = sep < 0 ? QByteArray() : m_string.mid(sep + 1);
    m_string.clear();
    if (n == 0 || n == 2) {
        QString t = QString::fromUtf8(rest).left(300);
        t.removeIf([](QChar c) { return c.category() == QChar::Other_Control || c.category() == QChar::Other_Format; });
        if (titleChanged) titleChanged(t);
    } else if (n == 7) {
        const QUrl u(QString::fromUtf8(rest));
        if (u.scheme() == QLatin1String("file") && directoryChanged) directoryChanged(u.path());
    } else if (n == 8) {                                        // 8;parametry;adres – pusty adres kończy odnośnik
        const QString url = QString::fromUtf8(rest.mid(rest.indexOf(';') + 1));
        m_pen.link = 0;
        if (url.isEmpty()) return;
        int id = m_linkIds.value(url, 0);
        if (!id && m_links.size() < MaxTable) { m_links << url; id = int(m_links.size()); m_linkIds.insert(url, id); }
        m_pen.link = quint16(id);
    } else if ((n == 10 || n == 11) && rest == "?") {
        const quint32 v = n == 10 ? ink : paper;
        answer(QStringLiteral("\x1b]%1;rgb:%2%2/%3%3/%4%4\x1b\\").arg(n).arg(v >> 16 & 255, 2, 16, QLatin1Char('0')).arg(v >> 8 & 255, 2, 16, QLatin1Char('0')).arg(v & 255, 2, 16, QLatin1Char('0')).toLatin1());
    }
}

// ---- zmiana rozmiaru: zawinięte wiersze składają się na nowo
void Screen::reflow(Rows &screen, int &x, int &y, int cols, int rows)
{
    int used = int(screen.size());
    const auto trim = [](std::vector<Cell> &c) { while (!c.empty() && c.back().blank()) c.pop_back(); };
    while (used > y + 1) {
        const auto &c = screen[used - 1].cells;
        if (!std::all_of(c.begin(), c.end(), [](const Cell &e) { return e.blank(); })) break;
        --used;
    }
    const size_t topLine = m_history.size(), cursorLine = topLine + y;
    const bool full = used == int(screen.size());
    std::deque<Line> old = std::move(m_history);
    for (int i = 0; i < used; ++i) old.push_back(std::move(screen[i]));

    std::deque<Line> out;
    size_t newLine = 0, newTop = 0;
    int newX = 0;
    for (size_t i = 0; i < old.size();) {
        std::vector<Cell> all;
        qsizetype cursor = -1, top = -1;
        for (bool more = true; more && i < old.size(); ++i) {
            more = old[i].wrapped;
            if (i == cursorLine) cursor = qsizetype(all.size()) + x;
            if (i == topLine) top = qsizetype(all.size());
            auto &c = old[i].cells;
            if (more && !c.empty() && !c.back().ch && !(c.back().attr & Cell::Tail)) c.pop_back();     // miejsce, w którym nie zmieścił się szeroki znak
            all.insert(all.end(), c.begin(), c.end());
        }
        trim(all);
        size_t from = 0;
        do {
            size_t to = qMin(all.size(), from + cols);
            if (to < all.size() && all[to].attr & Cell::Tail && to > from + 1) --to;
            if (cursor >= qsizetype(from)) { newLine = out.size(); newX = int(qMin<qsizetype>(cursor - from, cols - 1)); }
            if (top >= qsizetype(from)) newTop = out.size();
            Line l;
            l.cells.assign(all.begin() + from, all.begin() + to);
            l.wrapped = to < all.size();
            if (l.wrapped) l.cells.resize(cols);
            out.push_back(std::move(l));
            from = to;
        } while (from < all.size());
    }
    // pełny ekran trzyma się dołu; niepełny (po Ctrl+L) nie ściąga starych wierszy z historii
    size_t start = out.size() > size_t(rows) ? out.size() - rows : 0;
    if (!full) start = qMax(start, newTop);
    start = qMin(start, newLine);
    screen.assign(rows, Line { std::vector<Cell>(cols), false });
    for (size_t i = start; i < out.size() && i - start < size_t(rows); ++i) {
        screen[i - start] = std::move(out[i]);
        screen[i - start].cells.resize(cols);
    }
    out.resize(start);
    m_history = std::move(out);
    trimHistory();
    x = newX;
    y = int(newLine - start);
}

void Screen::resize(int cols, int rows)
{
    cols = qMax(2, cols); rows = qMax(1, rows);
    if (cols == m_cols && rows == m_rows) return;
    if (m_alt) {
        reflow(m_main, m_savedMain.x, m_savedMain.y, cols, rows);
        for (Line &l : m_lines) {
            if (cols < m_cols && l.cells[cols].attr & Cell::Tail) { l.cells[cols - 1].ch = 0; l.cells[cols - 1].attr &= ~Cell::Wide; }
            l.cells.resize(cols);
        }
        if (m_y >= rows) { m_lines.erase(m_lines.begin(), m_lines.begin() + (m_y - rows + 1)); m_y = rows - 1; }
        m_lines.resize(rows, Line { std::vector<Cell>(cols), false });
        m_x = qMin(m_x, cols - 1);
    } else reflow(m_lines, m_x, m_y, cols, rows);
    const int had = int(m_tabs.size());
    m_tabs.resize(cols);
    for (int i = had; i < cols; ++i) m_tabs[i] = i % 8 == 0;
    m_cols = cols; m_rows = rows;
    m_top = 0; m_bottom = rows - 1;
    m_wrapNext = false;
}

// ---- tekst: zaznaczenie, słowa, adresy, szukanie
QString Screen::text(Range r) const
{
    QString out;
    for (qint64 n = qMax(r.from.line, firstLine()); n <= r.to.line && n < endLine(); ++n) {
        const Line &l = line(n);
        const int from = n == r.from.line ? r.from.col : 0, to = n == r.to.line ? qMin(r.to.col, int(l.cells.size())) : int(l.cells.size());
        QString part;
        for (int x = from; x < to; ++x) if (!(l.cells[x].attr & Cell::Tail)) part += cellText(l.cells[x]);
        const bool ends = n < r.to.line && !l.wrapped;
        if (ends || (n == r.to.line && to == int(l.cells.size()))) while (part.endsWith(QLatin1Char(' '))) part.chop(1);
        out += part;
        if (ends) out += QLatin1Char('\n');
    }
    return out;
}

QString Screen::logicalText(qint64 &n, std::vector<Pos> &at) const
{
    QString out;
    at.clear();
    for (bool more = true; more && n < endLine(); ++n) {
        const Line &l = line(n);
        more = l.wrapped;
        for (int x = 0; x < int(l.cells.size()); ++x) {
            if (l.cells[x].attr & Cell::Tail) continue;
            const QString s = cellText(l.cells[x]);
            out += s;
            at.insert(at.end(), s.size(), Pos { n, x });
        }
    }
    return out;
}

Screen::Range Screen::logicalLine(qint64 n) const
{
    qint64 from = n, to = n;
    while (from > firstLine() && line(from - 1).wrapped) --from;
    while (to + 1 < endLine() && line(to).wrapped) ++to;
    return { { from, 0 }, { to, m_cols } };
}

static qsizetype indexOf(const std::vector<Screen::Pos> &at, Screen::Pos p)
{
    return std::upper_bound(at.begin(), at.end(), p) - at.begin() - 1;
}

Screen::Range Screen::word(Pos p) const
{
    qint64 n = logicalLine(p.line).from.line;
    std::vector<Pos> at;
    const QString s = logicalText(n, at);
    const qsizetype i = indexOf(at, p);
    if (i < 0 || p.line != at[i].line) return { p, p };
    const auto kind = [&](qsizetype k) { return s[k].isSpace() ? 0 : s[k].isLetterOrNumber() || s[k].isSurrogate() || s[k].isMark() || QStringLiteral("_-./~+%@:#=?&").contains(s[k]) ? 1 : 2; };
    qsizetype from = i, to = i;
    while (from > 0 && kind(from - 1) == kind(i) && kind(i) != 2) --from;
    while (to + 1 < s.size() && kind(to + 1) == kind(i) && kind(i) != 2) ++to;
    while (to > i && s[to] == QLatin1Char(':')) --to;                                  // „plik.cpp:12:” bez ostatniego dwukropka
    const Pos last = at[to];
    return { at[from], { last.line, last.col + (line(last.line).cells[last.col].attr & Cell::Wide ? 2 : 1) } };
}

QString Screen::urlAt(Pos p, Range *where) const
{
    const Line &l = line(p.line);
    if (p.col < 0 || p.col >= int(l.cells.size())) return {};
    static const QRegularExpression safe(QStringLiteral("^(https?|ftp|mailto):"), QRegularExpression::CaseInsensitiveOption);
    qint64 n = logicalLine(p.line).from.line;
    std::vector<Pos> at;
    const QString s = logicalText(n, at);
    const qsizetype i = indexOf(at, p);
    if (i < 0) return {};
    const auto range = [&](qsizetype from, qsizetype to) { if (where) *where = { at[from], { at[to].line, at[to].col + 1 } }; };
    if (const quint16 id = l.cells[p.col].link) {
        const QString url = linkTarget(id);
        if (!safe.match(url).hasMatch()) return {};
        const auto same = [&](qsizetype k) { return line(at[k].line).cells[at[k].col].link == id; };
        qsizetype from = i, to = i;
        while (from > 0 && same(from - 1)) --from;
        while (to + 1 < s.size() && same(to + 1)) ++to;
        range(from, to);
        return url;
    }
    static const QRegularExpression re(QStringLiteral("\\b(?:https?|ftp)://[^\\s<>\"'`{}|\\\\^│]+"), QRegularExpression::CaseInsensitiveOption);
    for (auto it = re.globalMatch(s); it.hasNext();) {
        const auto m = it.next();
        QString url = m.captured();
        for (;;) {                                              // kropka i nawias po adresie do niego nie należą
            const QChar c = url.back();
            if (QStringLiteral(".,;:!?").contains(c) || (c == QLatin1Char(')') && url.count(QLatin1Char('(')) < url.count(c)) || (c == QLatin1Char(']') && url.count(QLatin1Char('[')) < url.count(c))) url.chop(1);
            else break;
        }
        if (i >= m.capturedStart() && i < m.capturedStart() + url.size()) { range(m.capturedStart(), m.capturedStart() + url.size() - 1); return url; }
    }
    return {};
}

std::vector<Screen::Range> Screen::find(const QString &what, bool matchCase) const
{
    std::vector<Range> out;
    if (what.isEmpty()) return out;
    std::vector<Pos> at;
    for (qint64 n = firstLine(); n < endLine();) {
        const QString s = logicalText(n, at);
        for (qsizetype i = 0; (i = s.indexOf(what, i, matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive)) >= 0; i += what.size()) {
            const Pos last = at[i + what.size() - 1];
            out.push_back({ at[i], { last.line, last.col + (line(last.line).cells[last.col].attr & Cell::Wide ? 2 : 1) } });
        }
    }
    return out;
}
