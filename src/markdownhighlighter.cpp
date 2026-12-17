#include "markdownhighlighter.h"

#include <QColor>
#include <QFont>
#include <QTextDocument>

namespace {
// Tokyo Night
const QColor fg("#c0caf5");
const QColor fgDim("#a9b1d6");
const QColor muted("#565f89");
const QColor blue("#7aa2f7");
const QColor cyan("#7dcfff");
const QColor purple("#bb9af7");
const QColor green("#9ece6a");
const QColor orange("#ff9e64");
const QColor yellow("#e0af68");
const QColor red("#f7768e");
const QColor surface("#24283b");

const QStringList monoFamilies{QStringLiteral("JetBrains Mono"), QStringLiteral("Fira Code"),
                               QStringLiteral("Source Code Pro"), QStringLiteral("Hack"),
                               QStringLiteral("DejaVu Sans Mono"), QStringLiteral("monospace")};

QTextCharFormat colored(const QColor &c)
{
    QTextCharFormat f;
    f.setForeground(c);
    return f;
}

QTextCharFormat mono(const QColor &c)
{
    QTextCharFormat f = colored(c);
    f.setFontFamilies(monoFamilies);
    f.setFontFixedPitch(true);
    return f;
}
} // namespace

MarkdownHighlighter::MarkdownHighlighter(QObject *parent)
    : QSyntaxHighlighter(parent)
{
    buildFormats();
}


void MarkdownHighlighter::setTextDocument(QQuickTextDocument *doc)
{
    if (doc == m_quickDoc)
        return;
    m_quickDoc = doc;
    setDocument(doc ? doc->textDocument() : nullptr);
    emit textDocumentChanged();
}

void MarkdownHighlighter::setBaseFontSize(int px)
{
    if (px == m_baseSize || px <= 0)
        return;
    m_baseSize = px;
    buildFormats();
    rehighlight();
    emit baseFontSizeChanged();
}

void MarkdownHighlighter::buildFormats()
{
    const QColor headingColors[7] = {fg, blue, purple, cyan, green, yellow, orange};
    const double scale[7] = {1.0, 1.6, 1.4, 1.22, 1.1, 1.0, 1.0};
    for (int i = 1; i <= 6; ++i) {
        QTextCharFormat f = colored(headingColors[i]);
        f.setFontWeight(QFont::Bold);
        f.setProperty(QTextFormat::FontPixelSize, int(m_baseSize * scale[i] + 0.5));
        m_heading[i] = f;
    }

    m_marker = colored(muted);
    m_bold = colored(fg);
    m_bold.setFontWeight(QFont::Bold);
    m_italic = colored(fg);
    m_italic.setFontItalic(true);
    m_strike = colored(muted);
    m_strike.setFontStrikeOut(true);
    m_highlight = colored(yellow);
    m_highlight.setBackground(QColor(224, 175, 104, 45));

    m_code = mono(cyan);
    m_code.setBackground(surface);
    m_codeBlock = mono(green);
    m_fence = mono(muted);

    m_link = colored(blue);
    m_url = colored(muted);
    m_url.setFontUnderline(false);
    m_wiki = colored(purple);
    m_wiki.setFontUnderline(true);
    m_wiki.setUnderlineColor(QColor(187, 154, 247, 110));
    m_tag = colored(cyan);
    m_tag.setBackground(QColor(125, 207, 255, 28));

    m_quote = colored(fgDim);
    m_quote.setFontItalic(true);
    m_quoteMarker = colored(purple);
    m_listMarker = colored(orange);
    m_listMarker.setFontWeight(QFont::Bold);
    m_taskOpen = mono(blue);
    m_taskDone = mono(green);
    m_doneText = colored(muted);
    m_doneText.setFontStrikeOut(true);
    m_rule = colored(muted);
    Q_UNUSED(red);
}

void MarkdownHighlighter::apply(int start, int length, const QTextCharFormat &fmt)
{
    for (int i = start; i < start + length; ++i) {
        QTextCharFormat f = format(i);
        f.merge(fmt);
        setFormat(i, 1, f);
    }
}

bool MarkdownHighlighter::isFree(const QVector<bool> &mask, int start, int length) const
{
    for (int i = start; i < start + length && i < mask.size(); ++i)
        if (mask[i])
            return false;
    return true;
}

void MarkdownHighlighter::mark(QVector<bool> &mask, int start, int length) const
{
    for (int i = start; i < start + length && i < mask.size(); ++i)
        mask[i] = true;
}

void MarkdownHighlighter::highlightBlock(const QString &text)
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
    static const QRegularExpression headingRe(QStringLiteral("^(#{1,6})(\\s+)(.*)$"));
    static const QRegularExpression ruleRe(QStringLiteral("^ {0,3}([-*_])( *\\1){2,} *$"));
    static const QRegularExpression quoteRe(QStringLiteral("^(\\s*(?:>\\s?)+)"));
    static const QRegularExpression listRe(
        QStringLiteral("^(\\s*)([-*+]|\\d+[.)])(\\s+)(\\[( |x|X)\\]\\s)?"));

    const int len = text.length();

    // Fenced code blocks
    if (previousBlockState() == InFence) {
        setFormat(0, len, m_codeBlock);
        if (fenceRe.match(text).hasMatch()) {
            setFormat(0, len, m_fence);
            setCurrentBlockState(Normal);
        } else {
            setCurrentBlockState(InFence);
        }
        return;
    }
    setCurrentBlockState(Normal);

    if (auto m = fenceRe.match(text); m.hasMatch()) {
        setFormat(0, len, m_fence);
        const int langStart = m.capturedEnd();
        if (langStart < len) {
            QTextCharFormat lang = m_fence;
            lang.setForeground(orange);
            setFormat(langStart, len - langStart, lang);
        }
        setCurrentBlockState(InFence);
        return;
    }

    // Headings
    if (auto m = headingRe.match(text); m.hasMatch()) {
        const int level = m.capturedLength(1);
        setFormat(0, len, m_heading[level]);
        QTextCharFormat hashes = m_heading[level];
        hashes.setForeground(muted);
        setFormat(0, m.capturedLength(1), hashes);
        highlightInline(text, m.capturedStart(3));
        return;
    }

    // Horizontal rule
    if (ruleRe.match(text).hasMatch()) {
        setFormat(0, len, m_rule);
        return;
    }

    int from = 0;

    // Block quotes
    if (auto m = quoteRe.match(text); m.hasMatch()) {
        setFormat(0, len, m_quote);
        setFormat(0, m.capturedLength(1), m_quoteMarker);
        from = m.capturedEnd(1);
    }

    // Lists and tasks (matched after any quote prefix)
    {
        const QString rest = text.mid(from);
        if (auto m = listRe.match(rest); m.hasMatch()) {
            const int markerStart = from + m.capturedStart(2);
            apply(markerStart, m.capturedLength(2), m_listMarker);
            if (m.capturedLength(4) > 0) {
                const bool done = m.captured(5).compare(QLatin1String(" ")) != 0;
                const int boxStart = from + m.capturedStart(4);
                apply(boxStart, 3, done ? m_taskDone : m_taskOpen);
                if (done) {
                    const int textStart = from + m.capturedEnd(4);
                    apply(textStart, len - textStart, m_doneText);
                }
            }
            from += m.capturedEnd(0);
        }
    }

    highlightInline(text, from);
}

void MarkdownHighlighter::highlightInline(const QString &text, int from)
{
    static const QRegularExpression codeRe(QStringLiteral("(`+)(.+?)\\1"));
    static const QRegularExpression wikiRe(QStringLiteral("(!?\\[\\[)([^\\[\\]\\n]+?)(\\]\\])"));
    static const QRegularExpression linkRe(
        QStringLiteral("(!?\\[)([^\\]\\n]*)(\\]\\()([^)\\s]+(?:\\s+\"[^\"]*\")?)(\\))"));
    static const QRegularExpression urlRe(QStringLiteral("(?<![(<\\w])https?://[^\\s<>()]+"));
    static const QRegularExpression boldRe(QStringLiteral("(\\*\\*|__)(?=\\S)(.+?)(?<=\\S)\\1"));
    static const QRegularExpression italicStarRe(
        QStringLiteral("(?<![*\\w])\\*(?=[^\\s*])(.+?)(?<=[^\\s*])\\*(?!\\*)"));
    static const QRegularExpression italicUnderRe(
        QStringLiteral("(?<![_\\w])_(?=[^\\s_])(.+?)(?<=[^\\s_])_(?![_\\w])"));
    static const QRegularExpression strikeRe(QStringLiteral("~~(?=\\S)(.+?)(?<=\\S)~~"));
    static const QRegularExpression markRe(QStringLiteral("==(?=\\S)(.+?)(?<=\\S)=="));
    static const QRegularExpression tagRe(
        QStringLiteral("(?<![\\w#&/])#[\\p{L}_][\\p{L}\\p{N}_/-]*"));

    const int len = text.length();
    if (from >= len)
        return;
    QVector<bool> mask(len, false);
    for (int i = 0; i < from; ++i)
        mask[i] = true;

    // 1. inline code (protects its content from everything else)
    for (auto it = codeRe.globalMatch(text, from); it.hasNext();) {
        const auto m = it.next();
        apply(m.capturedStart(), m.capturedLength(), m_code);
        apply(m.capturedStart(1), m.capturedLength(1), m_fence);
        apply(m.capturedEnd(2), m.capturedLength(1), m_fence);
        mark(mask, m.capturedStart(), m.capturedLength());
    }

    // 2. wiki links
    for (auto it = wikiRe.globalMatch(text, from); it.hasNext();) {
        const auto m = it.next();
        if (!isFree(mask, m.capturedStart(), m.capturedLength()))
            continue;
        apply(m.capturedStart(1), m.capturedLength(1), m_marker);
        apply(m.capturedStart(2), m.capturedLength(2), m_wiki);
        apply(m.capturedStart(3), m.capturedLength(3), m_marker);
        mark(mask, m.capturedStart(), m.capturedLength());
    }

    // 3. markdown links / images
    for (auto it = linkRe.globalMatch(text, from); it.hasNext();) {
        const auto m = it.next();
        if (!isFree(mask, m.capturedStart(), m.capturedLength()))
            continue;
        apply(m.capturedStart(1), m.capturedLength(1), m_marker);
        apply(m.capturedStart(2), m.capturedLength(2), m_link);
        apply(m.capturedStart(3), m.capturedLength(3), m_marker);
        apply(m.capturedStart(4), m.capturedLength(4), m_url);
        apply(m.capturedStart(5), m.capturedLength(5), m_marker);
        mark(mask, m.capturedStart(), m.capturedLength());
    }

    // 4. bare URLs
    for (auto it = urlRe.globalMatch(text, from); it.hasNext();) {
        const auto m = it.next();
        if (!isFree(mask, m.capturedStart(), m.capturedLength()))
            continue;
        QTextCharFormat f = m_link;
        f.setFontUnderline(true);
        apply(m.capturedStart(), m.capturedLength(), f);
        mark(mask, m.capturedStart(), m.capturedLength());
    }

    auto emphasis = [&](const QRegularExpression &re, const QTextCharFormat &fmt, int markerLen) {
        for (auto it = re.globalMatch(text, from); it.hasNext();) {
            const auto m = it.next();
            if (!isFree(mask, m.capturedStart(), m.capturedLength()))
                continue;
            apply(m.capturedStart(), m.capturedLength(), fmt);
            apply(m.capturedStart(), markerLen, m_marker);
            apply(m.capturedEnd() - markerLen, markerLen, m_marker);
        }
    };

    // 5–8. emphasis (these may nest, so they don't claim the mask)
    emphasis(boldRe, m_bold, 2);
    emphasis(italicStarRe, m_italic, 1);
    emphasis(italicUnderRe, m_italic, 1);
    emphasis(strikeRe, m_strike, 2);
    emphasis(markRe, m_highlight, 2);

    // 9. tags
    for (auto it = tagRe.globalMatch(text, from); it.hasNext();) {
        const auto m = it.next();
        if (!isFree(mask, m.capturedStart(), m.capturedLength()))
            continue;
        apply(m.capturedStart(), m.capturedLength(), m_tag);
    }
}
