#pragma once

#include "painter.h"
#include "ptyprocess.h"
#include "screen.h"

#include <QElapsedTimer>
#include <QQuickItem>
#include <QTimer>

// Karta terminala: ekran, program i to, co między nimi a oknem – klawisze, mysz, zaznaczenie, schowek, przewijanie.
class Terminal : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(int cols READ cols NOTIFY sizeChanged)
    Q_PROPERTY(int rows READ rows NOTIFY sizeChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY sizeChanged)
    Q_PROPERTY(QColor ink MEMBER m_ink WRITE setInk NOTIFY lookChanged)
    Q_PROPERTY(QColor paper MEMBER m_paper WRITE setPaper NOTIFY lookChanged)
    Q_PROPERTY(QColor accent MEMBER m_accent WRITE setAccent NOTIFY lookChanged)
    Q_PROPERTY(bool still MEMBER m_still)                          // Dostępność → mniej animacji: kursor nie miga
    Q_PROPERTY(bool selected READ selected NOTIFY selectionChanged)
    Q_PROPERTY(QString hoverUrl READ hoverUrl NOTIFY hoverChanged)
    Q_PROPERTY(qreal scrollTop READ scrollTop WRITE setScrollTop NOTIFY scrolled)       // wiersze
    Q_PROPERTY(qreal scrollMax READ scrollMax NOTIFY scrolled)
    Q_PROPERTY(int found READ found NOTIFY foundChanged)
    Q_PROPERTY(int foundAt READ foundAt NOTIFY foundChanged)
public:
    explicit Terminal(QQuickItem *parent = nullptr);
    Q_INVOKABLE QString start(const QStringList &command, const QString &dir);
    Q_INVOKABLE bool running() const { return m_pty.running(); }
    Q_INVOKABLE QString busyWith() const;                          // co przerwie zamknięcie karty; "" – nic
    Q_INVOKABLE QString directory() const;
    Q_INVOKABLE void copy();
    Q_INVOKABLE QString clipboardText() const;
    Q_INVOKABLE bool pasteNeedsAsking() const;                     // kilka wierszy, a program odebrałby je jak wciśnięty Enter
    Q_INVOKABLE void paste() { pasteText(clipboardText()); }
    Q_INVOKABLE void insert(const QString &t) { pasteText(t); }
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void scrollPages(qreal pages);
    Q_INVOKABLE void scrollToEnd() { setScrollTop(scrollMax()); }
    Q_INVOKABLE void find(const QString &what, bool matchCase);
    Q_INVOKABLE void findNext(bool back);
    Q_INVOKABLE QString urlAt(qreal x, qreal y) const { return m_screen.urlAt(at({ x, y })); }

    QString title() const { return m_title; }
    int cols() const { return m_screen.cols(); }
    int rows() const { return m_screen.rows(); }
    int fontSize() const { return m_fontSize; }
    void setFontSize(int s);
    void setInk(const QColor &c) { m_ink = c; lookEdited(); }
    void setPaper(const QColor &c) { m_paper = c; lookEdited(); }
    void setAccent(const QColor &c) { m_accent = c; lookEdited(); }
    bool selected() const { return m_selection.from < m_selection.to; }
    QString selection() const { return m_screen.text(m_selection); }
    QString hoverUrl() const { return m_hoverUrl; }
    qreal scrollTop() const { return qreal(topLine() - m_screen.firstLine()); }
    void setScrollTop(qreal v);
    qreal scrollMax() const { return qreal(m_screen.screenLine() - m_screen.firstLine()); }
    int found() const { return int(m_found.size()); }
    int foundAt() const { return m_foundAt; }
    Screen &screen() { return m_screen; }
    QImage image() const { return m_image; }
    void pasteText(QString t);

    static QByteArray encodeKey(int key, Qt::KeyboardModifiers mods, const QString &text, bool appCursor);
    QVariant inputMethodQuery(Qt::InputMethodQuery q) const override;
signals:
    void titleChanged();
    void sizeChanged();
    void lookChanged();
    void selectionChanged();
    void hoverChanged();
    void scrolled();
    void foundChanged();
    void bell();
    void finished(int code, bool atOnce);          // atOnce: skończył się błędem zaraz po starcie – warto pokazać, co napisał
    void menuWanted(qreal x, qreal y);
    void openUrl(const QString &url);
protected:
    void updatePolish() override;
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &now, const QRectF &old) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void keyPressEvent(QKeyEvent *e) override;
    void inputMethodEvent(QInputMethodEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override { e->accept(); }      // drugie wciśnięcie już przyszło jako zwykłe
    void mouseUngrabEvent() override { m_dragging = false; m_autoScroll.stop(); }
    void hoverMoveEvent(QHoverEvent *e) override;
    void hoverLeaveEvent(QHoverEvent *) override { setHover({}, {}); }
    void wheelEvent(QWheelEvent *e) override;
    void focusInEvent(QFocusEvent *) override { focusEdited(true); }
    void focusOutEvent(QFocusEvent *) override { focusEdited(false); }
private:
    void received(const QByteArray &d);
    void send(const QByteArray &d);                // od człowieka: wraca na dół i zdejmuje zaznaczenie
    void refresh();                                // rysuj w najbliższej klatce
    void measure();
    void fit();
    void lookEdited();
    void focusEdited(bool on);
    qint64 topLine() const { return m_follow ? m_screen.screenLine() : m_top; }
    Screen::Pos at(QPointF p, bool nearest = false) const;         // nearest: granica między znakami, a nie znak
    void select(Screen::Pos a, Screen::Pos b);
    void extend(QPointF p);
    void clearSelection();
    void setHover(const QString &url, Screen::Range where);
    bool report(QPointF p, int button, bool down, bool motion, Qt::KeyboardModifiers mods);
    void showFound();
    qreal ratio() const;

    Screen m_screen { 80, 24 };
    Pty m_pty;
    TerminalPainter m_painter;
    QImage m_image;
    QTimer m_syncLimit, m_blink, m_autoScroll, m_searchLater;
    QElapsedTimer m_age;
    QString m_title, m_program, m_directory, m_preedit, m_hoverUrl, m_what;
    QStringList m_command;
    bool m_shell = false;
    int m_fontSize = 14;
    qreal m_ratio = 0;
    QColor m_ink { 0xf2, 0xf2, 0xf4 }, m_paper { 0x1b, 0x1b, 0x1f }, m_accent { 0x4a, 0x2a, 0x8c };
    bool m_still = false, m_follow = true, m_blinkOff = false, m_imageNew = false;
    qint64 m_top = 0;
    qreal m_wheel = 0;

    Screen::Range m_selection, m_anchor, m_hover;
    int m_clicks = 0;
    ulong m_lastClick = 0;
    QPointF m_lastPlace, m_dragPlace;
    bool m_dragging = false;
    int m_reported = -1;                           // przycisk zgłoszony programowi
    Screen::Pos m_reportedAt { -1, -1 };

    std::vector<Screen::Range> m_found;
    int m_foundAt = -1;
    bool m_matchCase = false;
};
