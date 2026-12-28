#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

#include <deque>
#include <functional>
#include <vector>

// Ekran terminala: sekwencje sterujące (xterm, VT220) → siatka znaków i historia. Bez okna i bez procesu – patrz Terminal i Pty.
struct Cell
{
    enum Attr : quint16 { Bold = 1, Faint = 2, Italic = 4, Underline = 8, Inverse = 16, Hidden = 32, Strike = 64, Wide = 128, Tail = 256, DoubleLine = 512, Curly = 1024 };
    enum : quint32 { Indexed = 0x01000000, Rgb = 0x02000000, Cluster = 0x80000000 };
    char32_t ch = 0;                // 0 – puste; Cluster | nr – znak ze znakami łączącymi
    quint32 fg = 0, bg = 0;         // 0 – domyślny; Indexed | nr; Rgb | rrggbb
    quint16 attr = 0, link = 0;     // link: Screen::linkTarget()
    bool blank() const { return !ch && !bg && !(attr & (Tail | Inverse | Underline | Strike)); }
};

struct Line
{
    std::vector<Cell> cells;
    bool wrapped = false;           // ciąg dalszy w następnym wierszu
};

class Screen
{
public:
    struct Pos { qint64 line = 0; int col = 0; auto operator<=>(const Pos &) const = default; };      // line: numer od początku, nie zmienia się przy przewijaniu
    struct Range { Pos from, to; };         // to: za ostatnim znakiem
    enum Mouse { NoMouse, Clicks, Drags, Moves };
    enum Shape { Block, Bar, UnderlineShape };

    Screen(int cols, int rows, int maxHistory = 10000);
    void feed(const char *data, qsizetype n);
    void feed(const QByteArray &d) { feed(d.constData(), d.size()); }
    void resize(int cols, int rows);

    int cols() const { return m_cols; }
    int rows() const { return m_rows; }
    qint64 firstLine() const { return m_dropped; }
    qint64 screenLine() const { return m_dropped + qint64(m_history.size()); }     // numer pierwszego wiersza ekranu
    qint64 endLine() const { return screenLine() + m_rows; }
    const Line &line(qint64 n) const;
    void clearHistory();

    int cursorX() const { return qMin(m_x, m_cols - 1); }
    int cursorY() const { return m_y; }
    bool cursorVisible = true, cursorBlink = false;
    Shape cursorShape = Block;
    bool appCursor = false, bracketedPaste = false, focusEvents = false, sgrMouse = false, wheelKeys = true, reverseScreen = false, synced = false;
    Mouse mouse = NoMouse;
    bool alternate() const { return m_alt; }

    QString cellText(const Cell &c) const;
    QString linkTarget(quint16 id) const { return m_links.value(id - 1); }
    QString text(Range r) const;                                    // zawinięte wiersze bez podziału
    Range word(Pos p) const;
    Range logicalLine(qint64 n) const;                              // cały wiersz razem z zawiniętymi częściami
    QString urlAt(Pos p, Range *where = nullptr) const;
    std::vector<Range> find(const QString &what, bool matchCase) const;

    // zdarzenia (ustawia Terminal)
    std::function<void(const QByteArray &)> reply;
    std::function<void(const QString &)> titleChanged, directoryChanged;
    std::function<void()> bell;
    quint32 paper = 0, ink = 0xffffff;      // rrggbb – odpowiedzi na pytanie o kolory

private:
    struct Saved { int x = 0, y = 0; Cell pen; bool origin = false, wrapNext = false; bool graphics[2] {}; int shift = 0; };
    using Rows = std::vector<Line>;
    void put(char32_t c);
    void combine(char32_t c);
    void control(uchar c);
    void escape(char c);
    void csi(char c);
    void osc();
    void sgr();
    void mode(int n, bool on, bool dec);
    int modeState(int n) const;             // DECRQM: 0 nieznany, 1 włączony, 2 wyłączony
    void useAlternate(bool on);
    void save() { m_saved = { m_x, m_y, m_pen, m_origin, m_wrapNext, { m_graphics[0], m_graphics[1] }, m_shift }; }
    void restore();
    void reset();
    void moveTo(int x, int y);
    void lineFeed();
    void reverseFeed();
    void scrollUp(int top, int bottom, int n);
    void scrollDown(int top, int bottom, int n);
    void erase(int y, int from, int to);
    void clearPair(int y, int x);           // połowa szerokiego znaku znika razem z drugą
    void trimHistory();
    void reflow(Rows &screen, int &x, int &y, int cols, int rows);
    Line emptyLine(int cols = -1) const;
    Cell eraser() const { Cell c; c.bg = m_pen.bg; return c; }
    int arg(int i, int def = 1) const { return i < int(m_args.size()) && m_args[i] > 0 ? m_args[i] : def; }
    void answer(const QByteArray &d) { if (reply) reply(d); }
    QString logicalText(qint64 &n, std::vector<Pos> &at) const;      // n – na koniec numer następnego wiersza

    int m_cols, m_rows, m_max;
    Rows m_lines, m_main;                   // m_main: zwykły ekran, gdy widać drugi (vim, less)
    std::deque<Line> m_history;
    qint64 m_dropped = 0;
    int m_x = 0, m_y = 0, m_top = 0, m_bottom = 0;
    bool m_wrapNext = false, m_origin = false, m_autowrap = true, m_insert = false, m_newLine = false, m_alt = false;
    bool m_graphics[2] {};
    int m_shift = 0;
    Cell m_pen;
    Saved m_saved, m_savedMain;
    std::vector<bool> m_tabs;
    char32_t m_last = 0;

    enum State { Ground, Escape, EscapeMore, Csi, CsiIgnore, Osc, OscEnd, Ignore, IgnoreEnd } m_state = Ground;
    std::vector<int> m_args;
    std::vector<bool> m_sub;                // po dwukropku
    char m_prefix = 0, m_middle = 0;
    QByteArray m_string;
    char32_t m_code = 0, m_least = 0;
    int m_need = 0;

    QStringList m_clusters, m_links;
    QHash<QString, int> m_clusterIds, m_linkIds;
};
