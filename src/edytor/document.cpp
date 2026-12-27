#include "document.h"
#include "highlighter.h"
#include "translator.h"

#include <QDir>
#include <QFileInfo>
#include <QQuickItem>
#include <QQuickTextDocument>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

Document::Document(QObject *parent) : QObject(parent) {}
Document::~Document() = default;

QString Document::name() const { return m_path.isEmpty() ? (number > 1 ? tl("Bez nazwy %1").arg(number) : tl("Bez nazwy")) : m_path.section(QLatin1Char('/'), -1); }
bool Document::modified() const { return (m_doc ? m_doc->isModified() : m_recovered) || m_look != m_savedLook; }

QString Document::text() const
{
    if (!m_doc) return m_initial;
    // nie toPlainText(): zamienia twarde spacje na zwykłe
    return m_doc->toRawText().replace(QChar(0x2029), QLatin1Char('\n'));
}

void Document::took(const TextFile::Loaded &l)
{
    m_look = m_savedLook = l.look;
    m_stamp = l.stamp;
    m_exact = l.exact;
    m_stale = m_missing = m_recovered = false;
    // czym wcina się ten plik: pierwszy wcięty wiersz (najmniejsze wcięcie z początku)
    int smallest = 0;
    bool tabs = false;
    qsizetype at = 0;
    for (int i = 0; i < 500 && at >= 0 && at < l.text.size(); ++i) {
        qsizetype n = at;
        while (n < l.text.size() && l.text[n] == QLatin1Char(' ')) ++n;
        if (n < l.text.size() && l.text[n] == QLatin1Char('\t') && n == at) { tabs = true; break; }
        if (const int w = int(n - at); w >= 2 && n < l.text.size() && !l.text[n].isSpace() && l.text[n] != QLatin1Char('*')) smallest = smallest ? qMin(smallest, w) : w;
        at = l.text.indexOf(QLatin1Char('\n'), at);
        if (at >= 0) ++at;
    }
    m_unit = tabs ? QStringLiteral("\t") : QString(smallest ? qMin(smallest, 8) : 4, QLatin1Char(' '));
}

QString Document::open(const QString &path)
{
    TextFile::Loaded l;
    if (QFileInfo::exists(path)) l = TextFile::load(path);
    else if (!QFileInfo(QFileInfo(path).path()).isDir()) l.error = tl("Nie ma katalogu „%1”.").arg(QFileInfo(path).path());
    if (!l.error.isEmpty()) return l.error;
    m_path = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    took(l);
    m_initial = l.text;
    if (m_doc) put(l.text);
    emit changed();
    return {};
}

void Document::put(const QString &text)
{
    m_doc->setPlainText(text);
    m_doc->setModified(false);
}

void Document::attach(QQuickTextDocument *doc)
{
    m_doc = doc->textDocument();
    m_doc->setUndoRedoEnabled(true);
    // rysowanie samych widocznych wierszy: Qt włącza je tylko dla tekstu z właściwości „text”
    if (auto *field = qobject_cast<QQuickItem *>(doc->parent())) field->setFlag(QQuickItem::ItemObservesViewport);
    put(m_initial);
    m_initial.clear();
    if (m_recovered) m_doc->setModified(true);
    m_paint = new Highlighter(this);                        // kolory i rodzaj przed dokumentem: jedno przejście przez tekst
    if (m_colors.size() == 5) m_paint->setColors({ m_colors[0], m_colors[1], m_colors[2], m_colors[3], m_colors[4] });
    m_paint->setKind(Highlighter::kindOf(name(), m_doc->firstBlock().text()));
    m_paint->setDocument(m_doc);
    connect(m_doc, &QTextDocument::modificationChanged, this, &Document::changed);
    connect(m_doc, &QTextDocument::contentsChange, this, [this](int, int removed, int added) { if (removed || added) emit edited(); });
    emit changed();
}

void Document::setColors(const QColor &comment, const QColor &string, const QColor &number_, const QColor &keyword, const QColor &found)
{
    m_colors = { comment, string, number_, keyword, found };
    if (m_paint) m_paint->setColors({ comment, string, number_, keyword, found });
}

void Document::setEncoding(const QString &e) { if (TextFile::encodings().contains(e) && e != m_look.encoding) { m_look.encoding = e; m_look.bom = e.startsWith(QLatin1String("UTF-16")); emit changed(); emit edited(); } }
void Document::setCrlf(bool on) { if (on != m_look.crlf) { m_look.crlf = on; emit changed(); emit edited(); } }

QVariantMap Document::write(const QString &path)
{
    const auto failed = [](const char *key, const QVariant &v) { return QVariantMap { { QStringLiteral("ok"), false }, { QLatin1String(key), v } }; };
    QString strange;
    const QByteArray b = TextFile::encode(text(), m_look, &strange);
    if (!strange.isEmpty()) return failed("strange", strange);
    if (const QString e = TextFile::save(path, b); !e.isEmpty()) return failed("error", e);
    m_path = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    m_stamp = TextFile::stamp(m_path);
    m_savedLook = m_look;
    m_forced.clear();
    m_exact = true;
    m_stale = m_missing = m_recovered = false;
    if (m_doc) m_doc->setModified(false);
    if (m_paint) m_paint->setKind(Highlighter::kindOf(name(), m_doc->firstBlock().text()));
    emit changed();
    return { { QStringLiteral("ok"), true } };
}

QVariantMap Document::save(bool force)
{
    if (m_path.isEmpty()) return { { QStringLiteral("ok"), false }, { QStringLiteral("nameless"), true } };
    if (!force && TextFile::stamp(m_path) != m_stamp) {
        check();
        if (m_stale && !m_missing) return { { QStringLiteral("ok"), false }, { QStringLiteral("stale"), true } };
    }
    return write(m_path);
}

QVariantMap Document::saveAs(const QString &path) { return write(path); }

QString Document::reload(const QString &encoding)
{
    const TextFile::Loaded l = TextFile::load(m_path, encoding.isEmpty() ? m_forced : encoding);
    if (!l.error.isEmpty()) return l.error;
    if (!encoding.isEmpty()) m_forced = encoding;
    emit reloading();
    took(l);
    if (m_doc) put(l.text); else m_initial = l.text;
    emit changed();
    emit reloaded();
    return {};
}

void Document::check()
{
    if (m_path.isEmpty()) return;
    const TextFile::Stamp now = TextFile::stamp(m_path);
    if (now == m_stamp) { if (m_stale || m_missing) { m_stale = m_missing = false; emit changed(); } return; }
    if (now.size < 0) { if (!m_missing) { m_missing = m_stale = true; emit changed(); } return; }
    // sama data albo ten sam tekst zapisany ponownie to nie zmiana
    const TextFile::Loaded l = TextFile::load(m_path, m_forced);
    if (l.error.isEmpty() && l.look == m_look && l.text == text()) {
        m_stamp = l.stamp;
        m_savedLook = m_look;
        m_stale = m_missing = m_recovered = false;
        if (m_doc) m_doc->setModified(false);
        emit changed();
        return;
    }
    if (!modified() && l.error.isEmpty()) { reload(); return; }
    if (!m_stale || m_missing) { m_stale = true; m_missing = false; emit changed(); }
}

QVariantMap Document::draft() const
{
    return { { QStringLiteral("path"), m_path }, { QStringLiteral("text"), text() }, { QStringLiteral("encoding"), m_look.encoding }, { QStringLiteral("bom"), m_look.bom },
             { QStringLiteral("crlf"), m_look.crlf }, { QStringLiteral("time"), QString::number(m_stamp.time) }, { QStringLiteral("size"), QString::number(m_stamp.size) },
             { QStringLiteral("inode"), QString::number(m_stamp.inode) }, { QStringLiteral("unit"), m_unit } };
}

void Document::recover(const QVariantMap &d)
{
    const auto s = [&](const char *k) { return d.value(QLatin1String(k)).toString(); };
    m_path = s("path");
    m_initial = s("text");
    m_look = { TextFile::encodings().contains(s("encoding")) ? s("encoding") : QStringLiteral("UTF-8"), d.value(QStringLiteral("bom")).toBool(), d.value(QStringLiteral("crlf")).toBool() };
    m_savedLook = m_look;
    m_stamp = { s("time").toLongLong(), s("size").toLongLong(), s("inode").toULongLong() };
    if (!s("unit").isEmpty()) m_unit = s("unit");
    m_recovered = true;
    check();                                                // plik mógł się w tym czasie zmienić
    emit changed();
}

// ---------- szukanie i pozycje ----------
QRegularExpression Document::pattern(const QString &what, bool matchCase)
{
    return QRegularExpression(QRegularExpression::escape(what), matchCase ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
}

QVariantMap Document::find(const QString &what, int from, bool back, bool matchCase)
{
    if (what.isEmpty()) return {};
    const QString t = text();
    const Qt::CaseSensitivity cs = matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
    qsizetype at = back ? (from > 0 ? t.lastIndexOf(what, from - 1, cs) : -1) : t.indexOf(what, from, cs);
    if (at < 0) at = back ? t.lastIndexOf(what, -1, cs) : t.indexOf(what, 0, cs);
    if (at < 0) return {};
    return { { QStringLiteral("start"), at }, { QStringLiteral("end"), at + what.size() } };
}

QList<qsizetype> Document::places(const QString &what, bool matchCase) const
{
    QList<qsizetype> out;
    if (what.isEmpty()) return out;
    const QString t = text();
    const Qt::CaseSensitivity cs = matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
    for (qsizetype i = t.indexOf(what, 0, cs); i >= 0; i = t.indexOf(what, i + what.size(), cs)) out << i;
    return out;
}

int Document::count(const QString &what, bool matchCase) const { return int(places(what, matchCase).size()); }

void Document::replace(int start, int end, const QString &with)
{
    if (!m_doc) return;
    const int last = m_doc->characterCount() - 1;
    QTextCursor c(m_doc);
    c.setPosition(qBound(0, start, last));
    c.setPosition(qBound(0, end, last), QTextCursor::KeepAnchor);
    c.insertText(with);
}

int Document::replaceAll(const QString &what, const QString &with, bool matchCase)
{
    if (!m_doc) return 0;
    const QList<qsizetype> all = places(what, matchCase);
    QTextCursor c(m_doc);
    c.beginEditBlock();
    for (auto i = all.crbegin(); i != all.crend(); ++i) {   // od końca: wcześniejsze miejsca się nie przesuwają
        c.setPosition(int(*i));
        c.setPosition(int(*i + what.size()), QTextCursor::KeepAnchor);
        c.insertText(with);
    }
    c.endEditBlock();
    return int(all.size());
}

void Document::highlight(const QString &what, bool matchCase)
{
    if (!m_paint) return;
    m_paint->setNeedle(what.isEmpty() || m_doc->characterCount() > (1 << 20) ? QRegularExpression() : pattern(what, matchCase));
}

QVariantMap Document::place(int position) const
{
    if (!m_doc) return { { QStringLiteral("line"), 1 }, { QStringLiteral("column"), 1 } };
    const QTextBlock b = m_doc->findBlock(position);
    return { { QStringLiteral("line"), b.blockNumber() + 1 }, { QStringLiteral("column"), position - b.position() + 1 } };
}
int Document::lineStart(int line) const { return m_doc ? m_doc->findBlockByNumber(qBound(1, line, m_doc->blockCount()) - 1).position() : 0; }
int Document::lines() const { return m_doc ? m_doc->blockCount() : 1; }

QString Document::newLine(int position) const
{
    QString out(QLatin1Char('\n'));
    if (!m_doc) return out;
    const QTextBlock b = m_doc->findBlock(position);
    const QString t = b.text().left(position - b.position());
    for (const QChar c : t) { if (c != QLatin1Char(' ') && c != QLatin1Char('\t')) break; out += c; }
    return out;
}

QVariantMap Document::shift(int start, int end, bool out)
{
    if (!m_doc) return {};
    QTextCursor c(m_doc);
    const int first = m_doc->findBlock(start).blockNumber();
    int last = m_doc->findBlock(end).blockNumber();
    if (last > first && m_doc->findBlock(end).position() == end) --last;    // zaznaczenie kończy się na początku następnego wiersza
    c.beginEditBlock();
    for (int i = first; i <= last; ++i) {
        const QTextBlock b = m_doc->findBlockByNumber(i);
        c.setPosition(b.position());
        if (!out) { if (!b.text().isEmpty()) c.insertText(m_unit); continue; }
        int n = 0;
        const QString t = b.text();
        if (t.startsWith(QLatin1Char('\t'))) n = 1;
        else while (n < (spaces() ? m_unit.size() : 4) && n < t.size() && t[n] == QLatin1Char(' ')) ++n;
        c.setPosition(b.position() + n, QTextCursor::KeepAnchor);
        c.removeSelectedText();
    }
    c.endEditBlock();
    const QTextBlock b = m_doc->findBlockByNumber(last);
    return { { QStringLiteral("start"), m_doc->findBlockByNumber(first).position() }, { QStringLiteral("end"), b.position() + b.length() - 1 } };
}
