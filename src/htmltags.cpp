#include "htmltags.h"

#include "texttools.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QVector>

namespace {

const QSet<QString> &blockTags()
{
    static const QSet<QString> s{
        QStringLiteral("p"), QStringLiteral("div"), QStringLiteral("center"), QStringLiteral("h1"), QStringLiteral("h2"),
        QStringLiteral("h3"), QStringLiteral("h4"), QStringLiteral("h5"), QStringLiteral("h6"), QStringLiteral("details"),
        QStringLiteral("summary"), QStringLiteral("section"), QStringLiteral("article"), QStringLiteral("header"),
        QStringLiteral("footer"), QStringLiteral("main"), QStringLiteral("figure"), QStringLiteral("figcaption"),
        QStringLiteral("blockquote"), QStringLiteral("dl"), QStringLiteral("dt"), QStringLiteral("dd")};
    return s;
}

// tags that only go around text, or have no counterpart: the text stays
const QSet<QString> &droppedTags()
{
    static const QSet<QString> s{
        QStringLiteral("span"), QStringLiteral("font"), QStringLiteral("small"), QStringLiteral("big"), QStringLiteral("sub"),
        QStringLiteral("sup"), QStringLiteral("u"), QStringLiteral("ins"), QStringLiteral("picture"), QStringLiteral("source"),
        QStringLiteral("abbr"), QStringLiteral("cite"), QStringLiteral("q"), QStringLiteral("var"), QStringLiteral("time"),
        QStringLiteral("nobr"), QStringLiteral("wbr"), QStringLiteral("video"), QStringLiteral("audio"),
        QStringLiteral("table"), QStringLiteral("thead"), QStringLiteral("tbody"), QStringLiteral("tr"), QStringLiteral("td"),
        QStringLiteral("th"), QStringLiteral("ul"), QStringLiteral("ol"), QStringLiteral("li")};
    return s;
}

const QHash<QString, QString> &inlineTags()
{
    static const QHash<QString, QString> h{
        {QStringLiteral("b"), QStringLiteral("**")}, {QStringLiteral("strong"), QStringLiteral("**")},
        {QStringLiteral("i"), QStringLiteral("*")}, {QStringLiteral("em"), QStringLiteral("*")},
        {QStringLiteral("s"), QStringLiteral("~~")}, {QStringLiteral("del"), QStringLiteral("~~")},
        {QStringLiteral("strike"), QStringLiteral("~~")}, {QStringLiteral("code"), QStringLiteral("`")},
        {QStringLiteral("kbd"), QStringLiteral("`")}, {QStringLiteral("samp"), QStringLiteral("`")},
        {QStringLiteral("tt"), QStringLiteral("`")}, {QStringLiteral("mark"), QStringLiteral("==")}};
    return h;
}

QString attribute(const QString &attrs, const QString &name)
{
    const QRegularExpression re(QStringLiteral("(?:^|\\s)%1\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)'|([^\\s\"'>]+))").arg(name),
                                QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(attrs);
    QString v = m.captured(1) + m.captured(2) + m.captured(3);
    v.replace(QLatin1String("&amp;"), QLatin1String("&"));
    v.replace(QLatin1String("&quot;"), QLatin1String("\""));
    return v.simplified();
}

QString address(QString url)
{
    url.replace(QLatin1Char(' '), QLatin1String("%20"));
    url.replace(QLatin1Char('('), QLatin1String("%28"));
    url.replace(QLatin1Char(')'), QLatin1String("%29"));
    return url;
}

class Converter
{
public:
    QString out;

    void run(const QString &text)
    {
        static const QRegularExpression tokenRe(
            QStringLiteral("(`+)[^\\n]+?\\1(?!`)" // code: left alone
                           "|<!--.*?-->"
                           "|<(/?)([a-zA-Z][a-zA-Z0-9-]*)"
                           "((?:\\s+[a-zA-Z_:@][\\w:.-]*(?:\\s*=\\s*(?:\"[^\"]*\"|'[^']*'|[^\\s\"'=<>`]+))?)*)\\s*/?>"),
            QRegularExpression::DotMatchesEverythingOption);
        int last = 0;
        auto m = tokenRe.match(text);
        while (m.hasMatch()) {
            plain(text.mid(last, m.capturedStart() - last));
            last = int(m.capturedEnd());
            const bool escaped = m.capturedStart() > 0 && text.at(m.capturedStart() - 1) == QLatin1Char('\\');
            if (!m.captured(1).isEmpty() || escaped)
                piece(m.captured());
            else if (!m.captured(3).isEmpty())
                last = tag(text, m, last);
            m = tokenRe.match(text, last);
        }
        plain(text.mid(last));
    }

private:
    struct Block {
        QString name;
        QChar align;
        bool inert; // in a list item, quote or table row, where a new paragraph would break it up
    };
    QVector<Block> m_blocks;
    bool m_tight = false;      // no blank line since the tag: newlines are only spaces
    bool m_needsAlign = false; // the next text starts a paragraph
    QStringList m_links;       // what each open <a> ends with

    bool inBlock() const { return !m_blocks.isEmpty() && !m_blocks.last().inert; }

    bool inStructure() const
    {
        static const QRegularExpression re(QStringLiteral("^\\s*(?:[-*+>|]|\\d+[.)]\\s)"));
        return re.match(out.mid(out.lastIndexOf(QLatin1Char('\n')) + 1)).hasMatch();
    }

    void newParagraph()
    {
        while (out.endsWith(QLatin1Char(' ')) || out.endsWith(QLatin1Char('\t')))
            out.chop(1);
        if (out.isEmpty())
            return;
        while (!out.endsWith(QLatin1String("\n\n")))
            out += QLatin1Char('\n');
    }

    // text or markup that goes in as it is
    void piece(const QString &s)
    {
        if (m_needsAlign && inBlock()) {
            m_needsAlign = false;
            if (!m_blocks.last().align.isNull())
                out += m_blocks.last().align;
        }
        out += s;
    }

    void plain(const QString &text)
    {
        if (text.isEmpty())
            return;
        if (!inBlock()) {
            out += text;
            return;
        }
        static const QRegularExpression blankRe(QStringLiteral("\\n[ \\t]*\\n\\s*"));
        const QStringList parts = text.split(blankRe);
        for (int i = 0; i < parts.size(); ++i) {
            if (i > 0) { // after a blank line it's ordinary Markdown again
                newParagraph();
                m_tight = false;
                m_needsAlign = true;
            }
            QString p = parts.at(i);
            if (m_tight) {
                static const QRegularExpression spaceRe(QStringLiteral("\\s+"));
                p.replace(spaceRe, QStringLiteral(" "));
                if (m_needsAlign && p.startsWith(QLatin1Char(' ')))
                    p.remove(0, 1);
            }
            if (p.trimmed().isEmpty()) {
                if (!m_needsAlign)
                    out += p;
                continue;
            }
            if (m_needsAlign && !m_tight) {
                static const QRegularExpression headRe(QStringLiteral("^ {0,3}#{1,6}\\s+"));
                static const QRegularExpression listRe(QStringLiteral("^\\s*(?:[-*+>|]\\s?|\\d+[.)]\\s)"));
                if (const auto h = headRe.match(p); h.hasMatch()) {
                    out += h.captured();
                    p.remove(0, h.capturedLength());
                } else if (listRe.match(p).hasMatch() && !p.startsWith(QLatin1String("**"))) {
                    m_needsAlign = false; // lists, quotes and tables have their own place
                }
            }
            piece(p);
        }
    }

    void close(const QString &name)
    {
        int at = int(m_blocks.size()) - 1;
        while (at >= 0 && m_blocks.at(at).name != name)
            --at;
        if (at < 0)
            return;
        const bool inert = m_blocks.at(at).inert;
        if (name == QLatin1String("summary"))
            out += QLatin1String("**");
        m_blocks.resize(at);
        if (inert)
            return;
        newParagraph();
        m_tight = m_needsAlign = inBlock();
    }

    // returns where to go on reading
    int tag(const QString &text, const QRegularExpressionMatch &m, int end)
    {
        const bool closing = !m.captured(2).isEmpty();
        const QString name = m.captured(3).toLower();
        const QString attrs = m.captured(4);

        if (blockTags().contains(name)) {
            if (closing) {
                close(name);
                return end;
            }
            if (name == QLatin1String("p") && !m_blocks.isEmpty() && m_blocks.last().name == name)
                close(name); // <p> ends the paragraph before it
            Block b{name, inBlock() ? m_blocks.last().align : QChar(), inStructure()};
            const QString align = attribute(attrs, QStringLiteral("align")).toLower();
            const QString style = attribute(attrs, QStringLiteral("style")).toLower().remove(QLatin1Char(' '));
            if (name == QLatin1String("center") || align == QLatin1String("center") || align == QLatin1String("middle")
                || style.contains(QLatin1String("text-align:center")))
                b.align = HtmlTags::AlignCenter;
            else if (align == QLatin1String("right") || style.contains(QLatin1String("text-align:right")))
                b.align = HtmlTags::AlignRight;
            else if (align == QLatin1String("left"))
                b.align = QChar();
            if (!b.inert) {
                newParagraph();
                if (name.size() == 2 && name.at(0) == QLatin1Char('h') && name.at(1).isDigit())
                    out += QString(name.at(1).digitValue(), QLatin1Char('#')) + QLatin1Char(' ');
                m_tight = m_needsAlign = true;
            }
            m_blocks.append(b);
            if (name == QLatin1String("summary"))
                piece(QStringLiteral("**"));
            return end;
        }

        if (const auto it = inlineTags().constFind(name); it != inlineTags().constEnd()) {
            piece(*it);
            return end;
        }
        if (name == QLatin1String("br")) {
            if (!closing)
                piece(QString(HtmlTags::LineBreak));
            // the newline after it is part of it
            while (end < text.size() && (text.at(end) == QLatin1Char(' ') || text.at(end) == QLatin1Char('\t')))
                ++end;
            const bool blankNext = end + 1 < text.size() && text.at(end) == QLatin1Char('\n') && text.at(end + 1) == QLatin1Char('\n');
            if (!inStructure() && !blankNext && end < text.size() && text.at(end) == QLatin1Char('\n'))
                ++end;
            return end;
        }
        if (name == QLatin1String("hr")) {
            if (!inStructure()) {
                newParagraph();
                out += QLatin1String("---\n\n");
                m_needsAlign = inBlock();
            }
            return end;
        }
        if (name == QLatin1String("img")) {
            const QString src = attribute(attrs, QStringLiteral("src"));
            if (src.isEmpty())
                return end;
            QString alt = attribute(attrs, QStringLiteral("alt"));
            alt.remove(QLatin1Char('[')).remove(QLatin1Char(']')).replace(QLatin1Char('|'), QLatin1Char('/'));
            QString md = QStringLiteral("![") + alt + QStringLiteral("](") + address(src);
            static const QRegularExpression widthRe(QStringLiteral("^(\\d+)(?:\\.\\d+)?(?:px|(%))?$"));
            if (const auto w = widthRe.match(attribute(attrs, QStringLiteral("width"))); w.hasMatch() && w.captured(1).toInt() > 0)
                md += QStringLiteral(" \"w=") + w.captured(1) + w.captured(2) + QLatin1Char('"');
            piece(md + QLatin1Char(')'));
            return end;
        }
        if (name == QLatin1String("a")) {
            if (closing) {
                if (!m_links.isEmpty()) {
                    // no spaces between the text and the end of the link
                    if (!m_links.last().isEmpty())
                        while (out.endsWith(QLatin1Char(' ')))
                            out.chop(1);
                    out += m_links.takeLast();
                }
                return end;
            }
            const QString href = attribute(attrs, QStringLiteral("href"));
            m_links << (href.isEmpty() ? QString() : QStringLiteral("](") + address(href) + QLatin1Char(')'));
            if (!href.isEmpty())
                piece(QStringLiteral("["));
            return end;
        }

        if (!closing && (name == QLatin1String("script") || name == QLatin1String("style"))) {
            const int e = int(text.indexOf(QLatin1String("</") + name, end, Qt::CaseInsensitive));
            const int gt = e < 0 ? -1 : int(text.indexOf(QLatin1Char('>'), e));
            return gt < 0 ? end : gt + 1;
        }
        // whole lists and tables
        if (!closing && (name == QLatin1String("table") || name == QLatin1String("ul") || name == QLatin1String("ol"))
            && !inStructure()) {
            const QRegularExpression pairRe(QStringLiteral("<(/?)%1\\b[^>]*>").arg(name), QRegularExpression::CaseInsensitiveOption);
            int depth = 1;
            for (auto it = pairRe.globalMatch(text, end); it.hasNext();) {
                const auto p = it.next();
                depth += p.captured(1).isEmpty() ? 1 : -1;
                if (depth > 0)
                    continue;
                const QString md = TextTools::htmlToMarkdown(text.mid(m.capturedStart(), p.capturedEnd() - m.capturedStart()));
                newParagraph();
                out += md.trimmed();
                newParagraph();
                m_needsAlign = inBlock();
                return int(p.capturedEnd());
            }
            return end; // never closed
        }

        if (!droppedTags().contains(name))
            piece(m.captured()); // not a tag we know: more likely a placeholder like <file>
        return end;
    }
};

} // namespace

namespace HtmlTags {

QStringList toMarkdown(const QStringList &lines)
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```+|~~~+)"));
    static const QRegularExpression hintRe(QStringLiteral("<[a-zA-Z/!]"));
    bool any = false;
    for (const QString &l : lines)
        if (hintRe.match(l).hasMatch()) {
            any = true;
            break;
        }
    if (!any)
        return lines;

    Converter c;
    QStringList chunk;
    const auto flush = [&] {
        if (chunk.isEmpty())
            return;
        c.run(chunk.join(QLatin1Char('\n')) + QLatin1Char('\n'));
        chunk.clear();
    };
    const auto keep = [&](const QString &line) {
        if (!c.out.isEmpty() && !c.out.endsWith(QLatin1Char('\n')))
            c.out += QLatin1Char('\n');
        c.out += line + QLatin1Char('\n');
    };
    QChar fence;
    for (const QString &line : lines) {
        const auto fm = fenceRe.match(line);
        if (fm.hasMatch()) {
            const QChar ch = fm.captured(1).at(0);
            flush();
            keep(line);
            if (fence.isNull())
                fence = ch;
            else if (fence == ch)
                fence = QChar();
        } else if (!fence.isNull() || (!line.isEmpty() && ((line.at(0) >= QChar(0xE008) && line.at(0) <= QChar(0xE00A))
                                           || line.at(0) == QChar(0xE012) || line.at(0) == QChar(0xE014)))) {
            flush(); // code, and the marks around embedded notes and callouts
            keep(line);
        } else {
            chunk << line;
        }
    }
    flush();
    if (c.out.endsWith(QLatin1Char('\n')))
        c.out.chop(1);
    return c.out.split(QLatin1Char('\n'));
}

} // namespace HtmlTags
