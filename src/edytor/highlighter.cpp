#include "highlighter.h"

#include <QFileInfo>

static const QSet<QString> &keywords()
{
    static const QSet<QString> k = [] {
        const QString all = QStringLiteral(
            "if else for while do switch case default break continue return goto try catch throw finally new delete this super class struct enum union interface extends implements "
            "import export from as package namespace using include public private protected static const constexpr final virtual override abstract void int long short char float double "
            "bool boolean auto var let function async await yield typeof instanceof in of true false null nullptr undefined template typename typedef inline extern unsigned signed "
            "fn mut pub impl trait match use mod where self Self dyn move ref loop func defer chan range type map go select "
            "def lambda pass raise except with elif is not and or global nonlocal None True False assert del "
            "then fi done esac local echo exit set unset alias source until end begin module require unless elsif nil "
            "property signal readonly required alias component string string_view size_t");
        const QStringList words = all.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        return QSet<QString>(words.begin(), words.end());
    }();
    return k;
}

Highlighter::Kind Highlighter::kindOf(const QString &fileName, const QString &firstLine)
{
    static const QHash<QString, Kind> kinds = [] {
        QHash<QString, Kind> h;
        const auto add = [&h](Kind k, const char *list) { for (const QString &s : QString::fromLatin1(list).split(QLatin1Char(' '))) h.insert(s, k); };
        add(CLike, "c cc cpp cxx h hh hpp js mjs ts jsx tsx qml java cs go rs php css scss json swift kt kts dart scala glsl frag vert m mm");
        add(Hash, "py sh bash zsh fish rb pl yaml yml toml ini conf cfg cmake desktop service timer properties mk r jl nix");
        add(Markup, "xml html htm xhtml svg ui qrc xsl rss");
        add(Markdown, "md markdown");
        return h;
    }();
    const QString name = fileName.section(QLatin1Char('/'), -1);
    if (const auto k = kinds.constFind(QFileInfo(name).suffix().toLower()); k != kinds.constEnd()) return *k;
    if (name == QLatin1String("CMakeLists.txt") || name == QLatin1String("Makefile") || name == QLatin1String("Dockerfile") || firstLine.startsWith(QLatin1String("#!"))) return Hash;
    return firstLine.startsWith(QLatin1String("<?xml")) ? Markup : Plain;
}

// Stan na końcu wiersza: 0 nic, 1 komentarz, 2 """, 3 '''
void Highlighter::code(const QString &line, bool hash)
{
    const auto end = [&](qsizetype from, const char *what) { const qsizetype e = line.indexOf(QLatin1String(what), from); return e < 0 ? qsizetype(-1) : e + qsizetype(qstrlen(what)); };
    qsizetype i = 0;
    const int was = previousBlockState();
    if (was >= 1 && was <= 3) {
        const qsizetype e = end(0, was == 1 ? "*/" : was == 2 ? "\"\"\"" : "'''");
        setFormat(0, int(e < 0 ? line.size() : e), was == 1 ? m_colors.comment : m_colors.string);
        if (e < 0) { setCurrentBlockState(was); return; }
        i = e;
    }
    setCurrentBlockState(0);
    while (i < line.size()) {
        const QChar c = line[i];
        if (hash ? c == QLatin1Char('#') && (i == 0 || line[i - 1].isSpace()) : QStringView(line).mid(i).startsWith(QLatin1String("//"))) { setFormat(int(i), int(line.size() - i), m_colors.comment); return; }
        if (!hash && QStringView(line).mid(i).startsWith(QLatin1String("/*"))) {
            const qsizetype e = end(i + 2, "*/");
            setFormat(int(i), int((e < 0 ? line.size() : e) - i), m_colors.comment);
            if (e < 0) { setCurrentBlockState(1); return; }
            i = e;
        } else if (hash && (QStringView(line).mid(i).startsWith(QLatin1String("\"\"\"")) || QStringView(line).mid(i).startsWith(QLatin1String("'''")))) {
            const bool two = c == QLatin1Char('"');
            const qsizetype e = end(i + 3, two ? "\"\"\"" : "'''");
            setFormat(int(i), int((e < 0 ? line.size() : e) - i), m_colors.string);
            if (e < 0) { setCurrentBlockState(two ? 2 : 3); return; }
            i = e;
        } else if (c == QLatin1Char('"') || c == QLatin1Char('\'') || c == QLatin1Char('`')) {
            qsizetype e = i + 1;
            while (e < line.size() && line[e] != c) e += line[e] == QLatin1Char('\\') ? 2 : 1;
            if (e >= line.size() && c == QLatin1Char('\'')) { ++i; continue; }          // apostrof w zwykłym zdaniu
            e = qMin(e + 1, line.size());
            setFormat(int(i), int(e - i), m_colors.string);
            i = e;
        } else if (c.isLetter() || c == QLatin1Char('_')) {
            qsizetype e = i;
            while (e < line.size() && (line[e].isLetterOrNumber() || line[e] == QLatin1Char('_'))) ++e;
            if (keywords().contains(line.mid(i, e - i))) setFormat(int(i), int(e - i), m_colors.keyword);
            i = e;
        } else if (c.isDigit()) {
            qsizetype e = i;
            while (e < line.size() && (line[e].isLetterOrNumber() || line[e] == QLatin1Char('.'))) ++e;
            setFormat(int(i), int(e - i), m_colors.number);
            i = e;
        } else ++i;
    }
}

void Highlighter::highlightBlock(const QString &line)
{
    const auto each = [&](const QRegularExpression &r, const QColor &c) { for (auto m = r.globalMatch(line); m.hasNext();) { const auto x = m.next(); setFormat(int(x.capturedStart()), int(x.capturedLength()), c); } };
    if (line.size() <= 20000) switch (m_kind) {             // zminifikowany plik w jednym wierszu: bez kolorów
    case Plain: break;
    case CLike: code(line, false); break;
    case Hash: code(line, true); break;
    case Markup: {
        static const QRegularExpression tag(QStringLiteral("</?[\\w:.-]+|/?>")), text(QStringLiteral("\"[^\"]*\"|'[^']*'")), attribute(QStringLiteral("[\\w:.-]+(?==)"));
        each(tag, m_colors.keyword); each(attribute, m_colors.number); each(text, m_colors.string);
        setCurrentBlockState(0);
        for (qsizetype i = previousBlockState() == 1 ? 0 : line.indexOf(QLatin1String("<!--")); i >= 0;) {
            const qsizetype e = line.indexOf(QLatin1String("-->"), i);
            setFormat(int(i), int((e < 0 ? line.size() : e + 3) - i), m_colors.comment);
            if (e < 0) { setCurrentBlockState(1); break; }
            i = line.indexOf(QLatin1String("<!--"), e + 3);
        }
        break;
    }
    case Markdown: {
        static const QRegularExpression head(QStringLiteral("^#{1,6} .*$")), inlineCode(QStringLiteral("`[^`]+`")), strong(QStringLiteral("\\*\\*[^*]+\\*\\*")), link(QStringLiteral("\\[[^\\]]*\\]\\([^)]*\\)"));
        const bool fence = line.startsWith(QLatin1String("```")), inside = previousBlockState() == 1;
        setCurrentBlockState(fence != inside ? 1 : 0);
        if (fence || inside) { setFormat(0, int(line.size()), m_colors.string); break; }
        each(head, m_colors.keyword); each(strong, m_colors.number); each(link, m_colors.comment); each(inlineCode, m_colors.string);
        break;
    }
    }
    if (m_needle.pattern().isEmpty()) return;
    for (auto m = m_needle.globalMatch(line); m.hasNext();) {
        const auto x = m.next();
        for (qsizetype i = x.capturedStart(); i < x.capturedEnd(); ++i) { QTextCharFormat f = format(int(i)); f.setBackground(m_colors.found); setFormat(int(i), 1, f); }
    }
}
