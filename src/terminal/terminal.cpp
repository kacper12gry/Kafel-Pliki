#include "terminal.h"

#include <QClipboard>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QPainter>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QStyleHints>

#include <cmath>
#include <wchar.h>

static constexpr int Margin = 4;                    // odstęp tekstu od brzegu, w pikselach okna

Terminal::Terminal(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    setFlag(ItemAcceptsInputMethod);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setActiveFocusOnTab(true);                                  // w QML Qt 6.8 tej właściwości tu nie widzi
    setCursor(Qt::IBeamCursor);
    m_screen.reply = [this](const QByteArray &d) { m_pty.write(d); };
    m_screen.titleChanged = [this](const QString &t) { const QString n = t.trimmed().isEmpty() ? m_program : t; if (n != m_title) { m_title = n; emit titleChanged(); } };
    m_screen.directoryChanged = [this](const QString &d) { m_directory = d; };
    m_screen.bell = [this] { emit bell(); };
    connect(&m_pty, &Pty::received, this, &Terminal::received);
    connect(&m_pty, &Pty::finished, this, [this](int code) { refresh(); emit finished(code, code != 0 && m_age.elapsed() < (m_shell ? 500 : 2000)); });
    // program, który zapowiedział rysowanie całej klatki (2026) i nie skończył, nie może zamrozić okna
    m_syncLimit.setSingleShot(true); m_syncLimit.setInterval(150);
    connect(&m_syncLimit, &QTimer::timeout, this, [this] { m_screen.synced = false; refresh(); });
    m_blink.setInterval(600);
    connect(&m_blink, &QTimer::timeout, this, [this] { m_blinkOff = !m_blinkOff; polish(); });
    m_autoScroll.setInterval(40);
    connect(&m_autoScroll, &QTimer::timeout, this, [this] {
        const qreal y = m_dragPlace.y(), over = y < 0 ? y : y > height() ? y - height() : 0;
        if (over == 0) { m_autoScroll.stop(); return; }
        setScrollTop(scrollTop() + (over < 0 ? -1 : 1) * (1 + std::floor(qAbs(over) / 30)));
        extend(m_dragPlace);
    });
    m_searchLater.setSingleShot(true); m_searchLater.setInterval(250);
    connect(&m_searchLater, &QTimer::timeout, this, [this] {
        m_found = m_screen.find(m_what, m_matchCase);
        m_foundAt = qMin(m_foundAt, int(m_found.size()) - 1);
        emit foundChanged();
        polish();
    });
}

QString Terminal::start(const QStringList &command, const QString &dir)
{
    m_shell = command.isEmpty();
    m_command = command;
    if (m_shell) {
        const QString sh = qEnvironmentVariable("SHELL");
        m_command = { QFileInfo(sh).isExecutable() ? sh : QStringLiteral("/bin/sh") };
    }
    m_program = QFileInfo(m_command.value(0)).fileName();
    m_directory = dir;
    if (m_title.isEmpty()) { m_title = m_program; emit titleChanged(); }
    m_age.start();
    return m_pty.start(m_command, dir, cols(), rows());
}

QString Terminal::busyWith() const
{
    if (!m_pty.running()) return {};
    const QString f = m_pty.foreground();
    return !f.isEmpty() ? f : m_shell ? QString() : m_program;
}

QString Terminal::directory() const
{
    const QString d = m_pty.directory();
    return d.isEmpty() ? m_directory : d;
}

void Terminal::received(const QByteArray &d)
{
    const qint64 first = m_screen.firstLine();
    m_screen.feed(d);
    if (!m_follow && m_top < m_screen.firstLine()) m_top = m_screen.firstLine();
    if (m_screen.alternate()) m_follow = true;
    if (selected() && (m_selection.from.line < m_screen.firstLine() || (first != m_screen.firstLine() && m_screen.firstLine() > m_selection.to.line))) clearSelection();
    if (!m_what.isEmpty() && !m_searchLater.isActive()) m_searchLater.start();
    refresh();
}

void Terminal::send(const QByteArray &d)
{
    if (d.isEmpty()) return;
    clearSelection();
    if (!m_follow) { m_follow = true; refresh(); }
    m_pty.write(d);
}

void Terminal::refresh()
{
    if (m_screen.synced) { if (!m_syncLimit.isActive()) m_syncLimit.start(); return; }
    m_syncLimit.stop();
    m_blinkOff = false;
    const bool blink = m_screen.cursorBlink && m_screen.cursorVisible && !m_still && hasActiveFocus() && isVisible();
    if (blink != m_blink.isActive()) { if (blink) m_blink.start(); else m_blink.stop(); }
    polish();
}

// ---- wielkość
qreal Terminal::ratio() const { return window() ? window()->effectiveDevicePixelRatio() : 1; }

void Terminal::setFontSize(int s)
{
    if (s == m_fontSize) return;
    m_fontSize = s;
    m_ratio = 0;
    fit();
    emit sizeChanged();
}

void Terminal::measure()
{
    const qreal r = ratio();
    if (r == m_ratio) return;
    m_ratio = r;
    m_painter.setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont), qRound(m_fontSize * r));
}

void Terminal::fit()
{
    if (width() < 20 || height() < 20 || !window()) return;     // jeszcze bez rozmiaru: program nie może dostać okna 1×1
    measure();
    const int c = int((width() - 2 * Margin) * m_ratio) / m_painter.cellWidth(), r = int((height() - 2 * Margin) * m_ratio) / m_painter.cellHeight();
    if (qMax(2, c) != cols() || qMax(1, r) != rows()) {
        const qreal back = scrollMax() - scrollTop();
        clearSelection();
        setHover({}, {});
        m_screen.resize(c, r);
        if (!m_follow) m_top = qMax(m_screen.firstLine(), m_screen.screenLine() - qint64(back));
        if (!m_what.isEmpty()) m_searchLater.start();
        m_found.clear();
        m_pty.resize(cols(), rows());
        emit sizeChanged();
        emit scrolled();
    }
    polish();
}

void Terminal::geometryChange(const QRectF &now, const QRectF &old)
{
    QQuickItem::geometryChange(now, old);
    if (now.size() != old.size()) fit();
}

void Terminal::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange) fit();
    else if (change == ItemVisibleHasChanged) refresh();
}

void Terminal::lookEdited()
{
    m_painter.setLook({ m_ink, m_paper, m_accent, m_paper.lightnessF() < 0.5f });
    m_screen.ink = m_ink.rgb() & 0xffffff;
    m_screen.paper = m_paper.rgb() & 0xffffff;
    emit lookChanged();
    polish();
}

void Terminal::focusEdited(bool on)
{
    if (m_screen.focusEvents) m_pty.write(on ? "\x1b[I" : "\x1b[O");
    refresh();
}

// ---- rysowanie: obraz powstaje tutaj, w wątku okna; wątek rysujący tylko go wysyła
void Terminal::updatePolish()
{
    if (!isVisible() || width() < 1 || height() < 1) return;
    measure();
    const QSize size(qCeil(width() * m_ratio), qCeil(height() * m_ratio));
    if (m_image.size() != size) m_image = QImage(size, QImage::Format_RGB32);
    const QRgb ground = (m_screen.reverseScreen ? m_ink : m_paper).rgb();
    m_image.fill(ground);
    QPainter p(&m_image);
    const int margin = qRound(Margin * m_ratio), h = m_painter.cellHeight();
    const qint64 top = topLine(), cursor = m_screen.screenLine() + m_screen.cursorY();
    const auto part = [&](const Screen::Range &r, qint64 n, int &from, int &to) {
        if (n < r.from.line || n > r.to.line) return;
        from = n == r.from.line ? r.from.col : 0;
        to = n == r.to.line ? r.to.col : cols();
    };
    auto hit = std::lower_bound(m_found.begin(), m_found.end(), top, [](const Screen::Range &r, qint64 n) { return r.to.line < n; });
    for (int y = 0; y < rows(); ++y) {
        const qint64 n = top + y;
        TerminalPainter::Marks marks;
        if (selected()) part(m_selection, n, marks.selectFrom, marks.selectTo);
        if (!m_hoverUrl.isEmpty()) part(m_hover, n, marks.linkFrom, marks.linkTo);
        for (auto it = hit; it != m_found.end() && it->from.line <= n; ++it) {
            int from = 0, to = 0;
            part(*it, n, from, to);
            if (to > from) marks.found.push_back({ from, to, it - m_found.begin() == m_foundAt });
        }
        if (n == cursor && m_screen.cursorVisible && !m_blinkOff && m_preedit.isEmpty()) {
            marks.cursor = m_screen.cursorX();
            marks.focused = hasActiveFocus();
            marks.shape = m_screen.cursorShape;
        }
        m_painter.row(p, m_screen, m_screen.line(n), cols(), { margin, margin + y * h }, marks);
        if (n == cursor && !m_preedit.isEmpty()) {
            int w = 0;
            for (const uint c : m_preedit.toUcs4()) w += c > 0x7f && ::wcwidth(wchar_t(c)) == 2 ? 2 : 1;
            const QRect r(margin + qMax(0, qMin(m_screen.cursorX(), cols() - w)) * m_painter.cellWidth(), margin + y * h, w * m_painter.cellWidth(), h);
            p.fillRect(r, m_accent);
            m_painter.text(p, m_preedit, r.topLeft(), Qt::white);
        }
    }
    p.end();
    m_imageNew = true;
    update();
    emit scrolled();
    updateInputMethod(Qt::ImCursorRectangle);
}

QSGNode *Terminal::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    if (m_image.isNull()) { delete node; return nullptr; }
    if (!node) { node = new QSGSimpleTextureNode; node->setOwnsTexture(true); m_imageNew = true; }
    if (m_imageNew) {
        node->setTexture(window()->createTextureFromImage(m_image, QQuickWindow::TextureIsOpaque));
        node->setFiltering(QSGTexture::Nearest);
        m_imageNew = false;
    }
    node->setRect(0, 0, m_image.width() / m_ratio, m_image.height() / m_ratio);
    return node;
}

// ---- przewijanie
void Terminal::setScrollTop(qreal v)
{
    const qint64 line = m_screen.firstLine() + qint64(qBound(0.0, std::round(v), scrollMax()));
    m_follow = line >= m_screen.screenLine();
    m_top = line;
    polish();
}

void Terminal::scrollPages(qreal pages) { setScrollTop(scrollTop() + pages * qMax(1, rows() - 1)); }

void Terminal::clearHistory()
{
    m_screen.clearHistory();
    clearSelection();
    m_follow = true;
    if (!m_what.isEmpty()) m_searchLater.start();
    refresh();
}

// ---- klawisze (xterm)
QByteArray Terminal::encodeKey(int key, Qt::KeyboardModifiers mods, const QString &text, bool appCursor)
{
    const int m = 1 + (mods & Qt::ShiftModifier ? 1 : 0) + (mods & Qt::AltModifier ? 2 : 0) + (mods & Qt::ControlModifier ? 4 : 0);
    const QByteArray mod = QByteArray::number(m);
    const auto letter = [&](char c) { return m > 1 ? "\x1b[1;" + mod + c : QByteArray(appCursor ? "\x1bO" : "\x1b[") + c; };
    const auto tilde = [&](int n) { return "\x1b[" + QByteArray::number(n) + (m > 1 ? ";" + mod : QByteArray()) + '~'; };
    const QByteArray esc = mods & Qt::AltModifier ? "\x1b" : "";
    switch (key) {
    case Qt::Key_Up: return letter('A');
    case Qt::Key_Down: return letter('B');
    case Qt::Key_Right: return letter('C');
    case Qt::Key_Left: return letter('D');
    case Qt::Key_Home: return letter('H');
    case Qt::Key_End: return letter('F');
    case Qt::Key_Insert: return tilde(2);
    case Qt::Key_Delete: return tilde(3);
    case Qt::Key_PageUp: return tilde(5);
    case Qt::Key_PageDown: return tilde(6);
    case Qt::Key_F1: case Qt::Key_F2: case Qt::Key_F3: case Qt::Key_F4: { const char c = char('P' + key - Qt::Key_F1); return m > 1 ? "\x1b[1;" + mod + c : QByteArray("\x1bO") + c; }
    case Qt::Key_F5: return tilde(15);
    case Qt::Key_F6: case Qt::Key_F7: case Qt::Key_F8: case Qt::Key_F9: case Qt::Key_F10: return tilde(17 + key - Qt::Key_F6);
    case Qt::Key_F11: return tilde(23);
    case Qt::Key_F12: return tilde(24);
    case Qt::Key_Backspace: return esc + (mods & Qt::ControlModifier ? '\x08' : '\x7f');
    case Qt::Key_Tab: return esc + '\t';
    case Qt::Key_Backtab: return "\x1b[Z";
    case Qt::Key_Return: case Qt::Key_Enter: return esc + '\r';
    case Qt::Key_Escape: return esc + '\x1b';
    }
    if (mods & Qt::ControlModifier) {
        if (key >= Qt::Key_A && key <= Qt::Key_Z) return esc + char(key - Qt::Key_A + 1);
        switch (key) {
        case Qt::Key_Space: case Qt::Key_At: case Qt::Key_2: return esc + '\0';
        case Qt::Key_BracketLeft: case Qt::Key_3: return esc + '\x1b';
        case Qt::Key_Backslash: case Qt::Key_4: return esc + '\x1c';
        case Qt::Key_BracketRight: case Qt::Key_5: return esc + '\x1d';
        case Qt::Key_AsciiCircum: case Qt::Key_6: return esc + '\x1e';
        case Qt::Key_Underscore: case Qt::Key_Slash: case Qt::Key_7: return esc + '\x1f';
        case Qt::Key_8: return esc + '\x7f';
        }
    }
    return text.isEmpty() ? QByteArray() : esc + text.toUtf8();
}

void Terminal::keyPressEvent(QKeyEvent *e)
{
    const QByteArray d = encodeKey(e->key(), e->modifiers(), e->text(), m_screen.appCursor);
    if (d.isEmpty()) { e->ignore(); return; }
    e->accept();
    send(d);
}

void Terminal::inputMethodEvent(QInputMethodEvent *e)
{
    m_preedit = e->preeditString();
    if (!e->commitString().isEmpty()) send(e->commitString().toUtf8());
    refresh();
    e->accept();
}

QVariant Terminal::inputMethodQuery(Qt::InputMethodQuery q) const
{
    switch (q) {
    case Qt::ImEnabled: return true;
    case Qt::ImHints: return int(Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    case Qt::ImCursorRectangle: {
        const qreal r = m_ratio > 0 ? m_ratio : 1;
        return QRectF(Margin + m_screen.cursorX() * m_painter.cellWidth() / r, Margin + m_screen.cursorY() * m_painter.cellHeight() / r, m_painter.cellWidth() / r, m_painter.cellHeight() / r);
    }
    default: return QQuickItem::inputMethodQuery(q);
    }
}

// ---- schowek
QString Terminal::clipboardText() const { return QGuiApplication::clipboard()->text(); }
bool Terminal::pasteNeedsAsking() const { return !m_screen.bracketedPaste && clipboardText().trimmed().contains(QLatin1Char('\n')); }

void Terminal::copy() { if (selected()) QGuiApplication::clipboard()->setText(selection()); }

void Terminal::pasteText(QString t)
{
    t.replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(QLatin1Char('\n'), QLatin1Char('\r'));
    // bez znaków sterujących: wklejony tekst nie może udawać klawiszy ani zakończyć wklejania przed czasem
    t.removeIf([](QChar c) { return (c.unicode() < 0x20 && c != QLatin1Char('\r') && c != QLatin1Char('\t')) || (c.unicode() >= 0x7f && c.unicode() < 0xa0); });
    if (t.isEmpty()) return;
    send(m_screen.bracketedPaste ? "\x1b[200~" + t.toUtf8() + "\x1b[201~" : t.toUtf8());
}

// ---- zaznaczenie i mysz
Screen::Pos Terminal::at(QPointF p, bool nearest) const
{
    const qreal r = m_ratio > 0 ? m_ratio : 1;
    const qreal x = (p.x() - Margin) * r / m_painter.cellWidth();
    const int y = qBound(0, int(std::floor((p.y() - Margin) * r / m_painter.cellHeight())), rows() - 1);
    return { topLine() + y, nearest ? qBound(0, qRound(x), cols()) : qBound(0, int(std::floor(x)), cols() - 1) };
}

void Terminal::select(Screen::Pos a, Screen::Pos b)
{
    if (b < a) std::swap(a, b);
    // połówki szerokiego znaku nie da się zaznaczyć
    const auto tail = [this](Screen::Pos p) { const Line &l = m_screen.line(p.line); return p.col < int(l.cells.size()) && l.cells[p.col].attr & Cell::Tail; };
    if (tail(a)) --a.col;
    if (tail(b)) ++b.col;
    if (m_selection.from == a && m_selection.to == b) return;
    m_selection = { a, b };
    emit selectionChanged();
    polish();
}

void Terminal::clearSelection() { if (selected()) { m_selection = {}; emit selectionChanged(); polish(); } }
void Terminal::selectAll() { select({ m_screen.firstLine(), 0 }, { m_screen.screenLine() + (m_screen.alternate() ? rows() - 1 : m_screen.cursorY()), cols() }); }

void Terminal::extend(QPointF p)
{
    if (m_clicks == 1) { select(m_anchor.from, at(p, true)); return; }
    const Screen::Range r = m_clicks == 2 ? m_screen.word(at(p)) : m_screen.logicalLine(at(p).line);
    select(qMin(m_anchor.from, r.from), qMax(m_anchor.to, r.to));
}

bool Terminal::report(QPointF p, int button, bool down, bool motion, Qt::KeyboardModifiers mods)
{
    const Screen::Pos c = at(p);
    const int x = c.col + 1, y = int(c.line - topLine()) + 1;
    int code = button + (motion ? 32 : 0) + (mods & Qt::AltModifier ? 8 : 0) + (mods & Qt::ControlModifier ? 16 : 0);
    if (m_screen.sgrMouse) m_pty.write("\x1b[<" + QByteArray::number(code) + ';' + QByteArray::number(x) + ';' + QByteArray::number(y) + (down ? 'M' : 'm'));
    else if (x < 224 && y < 224) {
        if (!down) code = (code & ~3) | 3;
        m_pty.write(QByteArray("\x1b[M") + char(32 + code) + char(32 + x) + char(32 + y));
    }
    return true;
}

void Terminal::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(Qt::MouseFocusReason);
    e->accept();
    const bool ours = e->modifiers() & Qt::ShiftModifier;       // Shift: mysz dla terminala, a nie dla programu
    if (e->button() == Qt::LeftButton && e->modifiers() & Qt::ControlModifier) {
        const QString url = m_screen.urlAt(at(e->position()));
        if (!url.isEmpty()) { emit openUrl(url); return; }
    }
    if (m_screen.mouse != Screen::NoMouse && !ours && m_follow) {
        m_reported = e->button() == Qt::LeftButton ? 0 : e->button() == Qt::MiddleButton ? 1 : 2;
        m_reportedAt = at(e->position());
        report(e->position(), m_reported, true, false, e->modifiers());
        return;
    }
    if (e->button() == Qt::RightButton) { emit menuWanted(e->position().x(), e->position().y()); return; }
    if (e->button() == Qt::MiddleButton) { pasteText(QGuiApplication::clipboard()->text(QClipboard::Selection)); return; }
    if (ours && selected()) { m_clicks = 1; m_anchor.from = at(e->position(), true) < m_selection.from ? m_selection.to : m_selection.from; m_dragging = true; extend(e->position()); return; }
    const bool again = e->timestamp() - m_lastClick < ulong(QGuiApplication::styleHints()->mouseDoubleClickInterval()) && (e->position() - m_lastPlace).manhattanLength() < 6;
    m_clicks = again ? m_clicks % 3 + 1 : 1;
    m_lastClick = e->timestamp();
    m_lastPlace = e->position();
    m_dragging = true;
    clearSelection();
    if (m_clicks == 1) m_anchor.from = m_anchor.to = at(e->position(), true);
    else {
        m_anchor = m_clicks == 2 ? m_screen.word(at(e->position())) : m_screen.logicalLine(at(e->position()).line);
        select(m_anchor.from, m_anchor.to);
    }
}

void Terminal::mouseMoveEvent(QMouseEvent *e)
{
    if (m_reported >= 0) {
        const Screen::Pos now = at(e->position());
        if (m_screen.mouse >= Screen::Drags && now != m_reportedAt) { m_reportedAt = now; report(e->position(), m_reported, true, true, e->modifiers()); }
        return;
    }
    if (!m_dragging) return;
    m_dragPlace = e->position();
    extend(m_dragPlace);
    if ((m_dragPlace.y() < 0 || m_dragPlace.y() > height()) && !m_autoScroll.isActive()) m_autoScroll.start();
}

void Terminal::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_reported >= 0) {
        if (m_screen.mouse != Screen::NoMouse) report(e->position(), m_reported, false, false, e->modifiers());
        m_reported = -1;
        return;
    }
    m_autoScroll.stop();
    if (!m_dragging) return;
    m_dragging = false;
    if (selected() && QGuiApplication::clipboard()->supportsSelection()) QGuiApplication::clipboard()->setText(selection(), QClipboard::Selection);
}

void Terminal::setHover(const QString &url, Screen::Range where)
{
    if (url == m_hoverUrl && where.from == m_hover.from) return;
    m_hoverUrl = url;
    m_hover = where;
    setCursor(url.isEmpty() ? Qt::IBeamCursor : Qt::PointingHandCursor);
    emit hoverChanged();
    polish();
}

void Terminal::hoverMoveEvent(QHoverEvent *e)
{
    Screen::Range where;
    const QString url = e->modifiers() & Qt::ControlModifier ? m_screen.urlAt(at(e->position()), &where) : QString();
    setHover(url, where);
    if (m_screen.mouse != Screen::Moves || e->modifiers() & Qt::ShiftModifier || !m_follow) return;
    if (const Screen::Pos now = at(e->position()); now != m_reportedAt) { m_reportedAt = now; report(e->position(), 3, true, true, e->modifiers()); }
}

void Terminal::wheelEvent(QWheelEvent *e)
{
    e->accept();
    if (e->modifiers() & Qt::ControlModifier) { e->ignore(); return; }         // wielkość tekstu: okno
    const qreal line = m_painter.cellHeight() / (m_ratio > 0 ? m_ratio : 1);
    const qreal move = !e->pixelDelta().isNull() ? e->pixelDelta().y() / line : e->angleDelta().y() / 120.0 * 3;
    if (move * m_wheel < 0) m_wheel = 0;
    m_wheel += move;
    const int lines = int(m_wheel);
    if (!lines) return;
    m_wheel -= lines;
    const bool ours = e->modifiers() & Qt::ShiftModifier;
    if (m_screen.mouse != Screen::NoMouse && !ours && m_follow)
        for (int i = 0; i < qMax(1, qAbs(lines) / 3); ++i) report(e->position(), lines > 0 ? 64 : 65, true, false, e->modifiers());
    else if (m_screen.alternate()) {
        if (m_screen.wheelKeys) m_pty.write(encodeKey(lines > 0 ? Qt::Key_Up : Qt::Key_Down, {}, {}, m_screen.appCursor).repeated(qAbs(lines)));
    } else setScrollTop(scrollTop() - lines);
}

// ---- szukanie
void Terminal::find(const QString &what, bool matchCase)
{
    m_what = what;
    m_matchCase = matchCase;
    m_found = m_screen.find(what, matchCase);
    m_foundAt = int(m_found.size()) - 1;                        // najbliższe końca: tam jest to, co przed chwilą wypisano
    showFound();
}

void Terminal::findNext(bool back)
{
    if (m_found.empty()) return;
    m_foundAt = (m_foundAt + (back ? -1 : 1) + int(m_found.size())) % int(m_found.size());
    showFound();
}

void Terminal::showFound()
{
    if (m_foundAt >= 0) {
        const qint64 n = m_found[m_foundAt].from.line, top = topLine();
        if (n < top || n >= top + rows()) setScrollTop(qreal(n - m_screen.firstLine()) - rows() / 2);
    }
    emit foundChanged();
    polish();
}
