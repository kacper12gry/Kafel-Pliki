#pragma once

#include <QColor>
#include <QRegularExpression>
#include <QSet>
#include <QSyntaxHighlighter>

// Kolorowanie kodu: komentarze, napisy, liczby i słowa kluczowe, rodzinami języków – oraz trafienia wyszukiwania.
class Highlighter : public QSyntaxHighlighter
{
public:
    enum Kind { Plain, CLike, Hash, Markup, Markdown };
    struct Colors { QColor comment, string, number, keyword, found; };
    explicit Highlighter(QObject *parent) : QSyntaxHighlighter(parent) {}
    static Kind kindOf(const QString &fileName, const QString &firstLine);
    void setKind(Kind k) { if (k != m_kind) { m_kind = k; if (document()) rehighlight(); } }
    void setColors(const Colors &c) { m_colors = c; if (document()) rehighlight(); }
    void setNeedle(const QRegularExpression &needle) { if (needle != m_needle) { m_needle = needle; if (document()) rehighlight(); } }

protected:
    void highlightBlock(const QString &line) override;

private:
    void code(const QString &line, bool hash);
    Kind m_kind = Plain;
    Colors m_colors;
    QRegularExpression m_needle;
};
