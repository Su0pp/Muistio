#include "markdownhighlighter.h"

#include "callouts.h"
#include "duedate.h"
#include "notestore.h"
#include "colorscheme.h"
#include "spellchecker.h"

#include <QColor>
#include <QFileInfo>
#include <QDate>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImageReader>
#include <QTextBlock>
#include <QTextDocument>
#include <QUrl>

// Used only to collapse blank lines inside folded sections without touching
// the undo history (see collapseEmptyHidden).
#ifdef MUISTIO_HAVE_GUI_PRIVATE
#include <private/qtextdocument_p.h>
#include <private/qtextformat_p.h>
#endif

namespace {
// Current palette (Tokyo Night, or turned towards the wallpaper by ColorScheme)
QColor fg, fgDim, muted, blue, cyan, purple, green, orange, yellow, red, surface;

void loadColors()
{
    fg = ColorScheme::color("text", "#c0caf5");
    fgDim = ColorScheme::color("textDim", "#a9b1d6");
    muted = ColorScheme::color("textFaint", "#565f89");
    blue = ColorScheme::color("blue", "#7aa2f7");
    cyan = ColorScheme::color("cyan", "#7dcfff");
    purple = ColorScheme::color("purple", "#bb9af7");
    green = ColorScheme::color("green", "#9ece6a");
    orange = ColorScheme::color("orange", "#ff9e64");
    yellow = ColorScheme::color("yellow", "#e0af68");
    red = ColorScheme::color("red", "#f7768e");
    surface = ColorScheme::color("surfaceHigh", "#24283b");
}

QColor alpha(QColor c, int a)
{
    c.setAlpha(a);
    return c;
}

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

NoteStore *MarkdownHighlighter::s_store = nullptr;

MarkdownHighlighter::MarkdownHighlighter(QObject *parent)
    : QSyntaxHighlighter(parent)
{
    buildFormats();
    // follow wallpaper colours; wait for the fade to finish before re-highlighting
    m_colorTimer.setSingleShot(true);
    m_colorTimer.setInterval(120);
    connect(&m_colorTimer, &QTimer::timeout, this, [this] {
        buildFormats();
        rehighlight();
    });
    if (ColorScheme *cs = ColorScheme::instance())
        connect(cs, &ColorScheme::colorsChanged, &m_colorTimer, qOverload<>(&QTimer::start));
    m_spellSignal.setSingleShot(true);
    m_spellSignal.setInterval(0);
    connect(&m_spellSignal, &QTimer::timeout, this, &MarkdownHighlighter::spellingChanged);
    // spell check switched, languages changed, a word added: mark again
    if (SpellChecker *sc = SpellChecker::instance())
        connect(sc, &SpellChecker::changed, this, &MarkdownHighlighter::checkSpelling);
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

void MarkdownHighlighter::setLivePreview(bool on)
{
    if (on == m_live)
        return;
    m_live = on;
    rehighlight();
    applyFolds();
    emit livePreviewChanged();
    emit layoutChanged();
}

void MarkdownHighlighter::setNotePath(const QString &p)
{
    if (p == m_notePath)
        return;
    m_notePath = p;
    m_imageSizes.clear();
    emit notePathChanged();
}

void MarkdownHighlighter::setContentWidth(qreal w)
{
    if (qAbs(w - m_contentWidth) < 1 || w <= 0)
        return;
    m_contentWidth = w;
    if (m_live && document()) {
        // image heights depend on the width
        for (QTextBlock b = document()->begin(); b.isValid(); b = b.next())
            if (b.text().contains(QLatin1Char('!')))
                rehighlightBlock(b);
        emit layoutChanged();
    }
    emit contentWidthChanged();
}

void MarkdownHighlighter::setFolded(const QStringList &keys)
{
    if (keys == m_folded)
        return;
    m_folded = keys;
    applyFolds();
    emit foldedChanged();
}

bool MarkdownHighlighter::isActiveBlock(int n) const
{
    return n >= m_activeFirst && n <= m_activeLast;
}

void MarkdownHighlighter::setActiveRange(int startPos, int endPos)
{
    QTextDocument *doc = document();
    if (!doc)
        return;
    const int first = startPos < 0 ? -1 : doc->findBlock(startPos).blockNumber();
    const int last = startPos < 0 ? -1 : doc->findBlock(qMax(startPos, endPos)).blockNumber();
    if (first == m_activeFirst && last == m_activeLast)
        return;
    const int oldFirst = m_activeFirst, oldLast = m_activeLast;
    m_activeFirst = first;
    m_activeLast = last;
    if (!m_live)
        return;
    QSet<int> touched;
    for (int i = oldFirst; i >= 0 && i <= oldLast; ++i)
        touched.insert(i);
    for (int i = first; i <= last; ++i)
        touched.insert(i);
    for (int n : std::as_const(touched)) {
        const QTextBlock b = doc->findBlockByNumber(n);
        if (b.isValid())
            rehighlightBlock(b);
    }
    emit layoutChanged();
}

int MarkdownHighlighter::blockAt(int pos) const
{
    return document() ? document()->findBlock(qMax(0, pos)).blockNumber() : -1;
}

QString MarkdownHighlighter::resolveImage(const QString &spec) const
{
    // spec: "wiki:name" for ![[name]], or a path/URL for ![alt](path)
    if (!s_store)
        return {};
    if (spec.startsWith(QLatin1String("wiki:")))
        return s_store->findFile(spec.mid(5), m_notePath);
    const QString p = s_store->resolveRelative(spec, m_notePath);
    return QFileInfo(p).isFile() ? p : QString();
}

QSize MarkdownHighlighter::imageSize(const QString &spec) const
{
    const QString key = spec + QLatin1Char('@') + QString::number(int(m_contentWidth));
    auto it = m_imageSizes.constFind(key);
    if (it != m_imageSizes.constEnd())
        return *it;
    QSize sz;
    const QString file = resolveImage(spec);
    if (!file.isEmpty()) {
        sz = QImageReader(file).size();
        if (sz.isValid()) {
            const qreal maxW = qMax<qreal>(80, m_contentWidth);
            if (sz.width() > maxW)
                sz = QSize(int(maxW), int(sz.height() * maxW / sz.width()));
            if (sz.height() > 480)
                sz = QSize(int(sz.width() * 480.0 / sz.height()), 480);
        }
    }
    m_imageSizes.insert(key, sz);
    return sz;
}

void MarkdownHighlighter::buildFormats()
{
    loadColors();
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
    m_highlight.setBackground(alpha(yellow, 45));

    m_code = mono(cyan);
    m_code.setBackground(surface);
    m_codeBlock = mono(green);
    m_fence = mono(muted);

    m_link = colored(blue);
    m_url = colored(muted);
    m_url.setFontUnderline(false);
    m_wiki = colored(purple);
    m_wiki.setFontUnderline(true);
    m_wiki.setUnderlineColor(alpha(purple, 110));
    m_tag = colored(cyan);
    m_tag.setBackground(alpha(cyan, 28));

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
    m_hides.clear();
    m_hrLine = false;
    m_bareCallout = false;
    m_imageSpec.clear();
    m_embedTarget.clear();
    highlightImpl(text);
    const int n = currentBlock().blockNumber();
    if (hasProse(n, currentBlockState(), previousBlockState()))
        markMisspelled(currentBlock(), text);
    else if (currentBlockUserData()) {
        setCurrentBlockUserData(nullptr);
        m_spellSignal.start();
    }
    if (m_live && m_hiddenBlocks.contains(n)) {
        // folded away: shrink the whole line to (almost) nothing
        m_hides.clear();
        m_hrLine = false;
        m_imageSpec.clear();
        m_embedTarget.clear();
        m_hides.append({0, int(text.length()), 0});
        applyLive(text);
        return;
    }
    if (m_live && !isActiveBlock(n))
        applyLive(text);
}

void MarkdownHighlighter::applyLive(const QString &text)
{
    const int len = text.length();
    if (!m_imageSpec.isEmpty()) {
        const QSize sz = imageSize(m_imageSpec);
        if (sz.isValid() && len > 0) {
            // one transparent giant character reserves the image's height
            QTextCharFormat big;
            big.setForeground(Qt::transparent);
            big.setProperty(QTextFormat::FontPixelSize, qMax(8, int(sz.height() / 1.17)));
            big.setFontLetterSpacingType(QFont::AbsoluteSpacing);
            big.setFontLetterSpacing(0);
            setFormat(0, 1, big);
            m_hides.clear();
            m_hides.append({1, len - 1, 0});
        }
    }
    if (!m_embedTarget.isEmpty() && len > 0) {
        // the card is drawn by the view; reserve its height the same way
        const int h = m_embedHeights.value(m_embedTarget, 96);
        QTextCharFormat big;
        big.setForeground(Qt::transparent);
        big.setProperty(QTextFormat::FontPixelSize, qMax(8, int(h / 1.17)));
        big.setFontLetterSpacingType(QFont::AbsoluteSpacing);
        big.setFontLetterSpacing(0);
        setFormat(0, 1, big);
        m_hides.clear();
        m_hides.append({1, len - 1, 0});
    }
    if (m_hrLine) {
        QTextCharFormat t;
        t.setForeground(Qt::transparent);
        setFormat(0, len, t);
        return;
    }
    if (m_bareCallout) {
        QTextCharFormat t;
        t.setForeground(Qt::transparent);
        setFormat(0, 1, t);
    }
    for (const Hide &h : std::as_const(m_hides)) {
        for (int i = h.start; i < h.start + h.length && i < len; ++i) {
            QTextCharFormat f = format(i);
            f.setForeground(Qt::transparent);
            f.clearBackground();
            f.setFontUnderline(false);
            f.setFontStrikeOut(false);
            f.setProperty(QTextFormat::FontPixelSize, 1);
            f.setFontLetterSpacingType(QFont::AbsoluteSpacing);
            // a small negative spacing cancels most of the 1px glyph's advance
            f.setFontLetterSpacing(i == h.start + h.length - 1 && h.gap > 0 ? h.gap : -0.45);
            setFormat(i, 1, f);
        }
    }
    // nothing left to see (an empty task or quote line): keep the line's height
    if (m_imageSpec.isEmpty() && m_embedTarget.isEmpty() && !m_bareCallout) {
        int hidden = 0;
        for (const Hide &h : std::as_const(m_hides))
            hidden += h.length;
        if (len > 0 && hidden >= text.trimmed().size() && hidden > 0) {
            QTextCharFormat t;
            t.setForeground(Qt::transparent);
            setFormat(0, 1, t);
        }
    }
}

void MarkdownHighlighter::highlightImpl(const QString &text)
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
    static const QRegularExpression headingRe(QStringLiteral("^(#{1,6})(\\s+)(.*)$"));
    static const QRegularExpression ruleRe(QStringLiteral("^ {0,3}([-*_])( *\\1){2,} *$"));
    static const QRegularExpression quoteRe(QStringLiteral("^(\\s*(?:>\\s?)+)"));
    static const QRegularExpression listRe(
        QStringLiteral("^(\\s*)([-*+]|\\d+[.)])(\\s+)(\\[( |x|X)\\]\\s)?"));

    static const QRegularExpression imageLineRe(
        QStringLiteral("^\\s*!(?:\\[\\[([^\\]|]+)(?:\\|[^\\]]*)?\\]\\]|\\[[^\\]]*\\]\\(([^)\\s]+)\\))\\s*$"));
    const int len = text.length();

    // YAML front matter at the very top stays as source
    if (previousBlockState() == InFrontMatter
        || (currentBlock().blockNumber() == 0 && text.trimmed() == QLatin1String("---"))) {
        setFormat(0, len, m_fence);
        const bool opening = currentBlock().blockNumber() == 0;
        const bool closing = !opening && (text.trimmed() == QLatin1String("---") || text.trimmed() == QLatin1String("..."));
        setCurrentBlockState(closing ? Normal : InFrontMatter);
        return;
    }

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
    // callouts: a quote whose first line has a type
    Callouts::Header callout;
    if (Callouts::isQuoteLine(text)) {
        const bool inside = previousBlockState() == InCallout || previousBlockState() == InCalloutFence;
        const QString rest = Callouts::unquoted(text);
        const bool fence = fenceRe.match(rest).hasMatch();
        if (inside && (fence || previousBlockState() == InCalloutFence)) {
            // code in a callout
            const int start = len - int(rest.size());
            setFormat(0, start, m_quoteMarker);
            setFormat(start, len - start, fence ? m_fence : m_codeBlock);
            addHide(0, start, 16);
            setCurrentBlockState(fence == (previousBlockState() == InCalloutFence) ? InCallout : InCalloutFence);
            return;
        }
        if (!inside && !Callouts::isQuoteLine(currentBlock().previous().text()))
            callout = Callouts::parse(text);
        setCurrentBlockState(callout.valid || inside ? InCallout : Normal);
    } else {
        setCurrentBlockState(Normal);
    }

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
        addHide(0, m.capturedEnd(2));
        highlightInline(text, m.capturedStart(3));
        return;
    }

    // Horizontal rule
    if (ruleRe.match(text).hasMatch()) {
        setFormat(0, len, m_rule);
        m_hrLine = true;
        return;
    }

    // A line that is only an image embed
    if (auto m = imageLineRe.match(text); m.hasMatch()) {
        static const QSet<QString> exts{"png", "jpg", "jpeg", "gif", "webp", "bmp", "svg", "avif"};
        const QString wiki = m.captured(1).trimmed();
        const QString spec = wiki.isEmpty() ? m.captured(2) : QStringLiteral("wiki:") + wiki;
        if (!wiki.isEmpty() ? exts.contains(QFileInfo(wiki).suffix().toLower()) : true)
            m_imageSpec = spec;
        else if (isNoteEmbed(wiki))
            m_embedTarget = wiki, m_hasEmbeds = true;
    }

    // Table rows: monospace and with nothing hidden, so the columns line up
    static const QRegularExpression tableRe(QStringLiteral("^\\s*(?:>\\s?)*\\|.*\\|\\s*$"));
    if (tableRe.match(text).hasMatch()) {
        setFormat(0, len, mono(fg));
        highlightInline(text, 0);
        m_hides.clear();
        static const QRegularExpression borderRe(
            QStringLiteral("^\\s*(?:>\\s?)+|^[\\s>|:-]+$|\\[\\[[^\\]\\n]*\\]\\]|\\\\.|\\|"));
        for (auto it = borderRe.globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            if (!m.captured().startsWith(QLatin1Char('[')) && !m.captured().startsWith(QLatin1Char('\\')))
                setFormat(int(m.capturedStart()), int(m.capturedLength()), mono(muted));
        }
        return;
    }

    int from = 0;

    if (callout.valid) {
        m_hasCallouts = true;
        QTextCharFormat type = colored(ColorScheme::color(callout.type.color == QLatin1String("fgDim")
                                                              ? "textDim" : callout.type.color.toLatin1().constData(), "#7aa2f7"));
        type.setFontWeight(QFont::DemiBold);
        setFormat(0, len, type);
        setFormat(0, int(text.indexOf(QLatin1Char('['))), m_quoteMarker);
        m_bareCallout = callout.title.isEmpty();
        if (m_bareCallout)
            addHide(1, len - 1); // the first character keeps the line's height
        else
            addHide(0, qMin(callout.prefix, len), 40); // room for the icon
        highlightInline(text, qMin(callout.prefix, len));
        return;
    }

    // Block quotes
    if (auto m = quoteRe.match(text); m.hasMatch()) {
        if (currentBlockState() != InCallout) // a callout's text is ordinary text
            setFormat(0, len, m_quote);
        setFormat(0, m.capturedLength(1), m_quoteMarker);
        addHide(0, m.capturedLength(1), 16);
        from = m.capturedEnd(1);
        // a callout in a callout: its title in its own colour
        static const QRegularExpression innerRe(QStringLiteral("^\\[!([^\\]]+)\\][+-]?\\s+(?=\\S)"));
        if (currentBlockState() == InCallout && m.captured(1).count(QLatin1Char('>')) > 1)
            if (const auto in = innerRe.match(text.mid(from)); in.hasMatch()) {
                const QString color = Callouts::find(in.captured(1)).color;
                QTextCharFormat type = colored(ColorScheme::color(
                    color == QLatin1String("fgDim") ? "textDim" : color.toLatin1().constData(), "#7aa2f7"));
                type.setFontWeight(QFont::DemiBold);
                setFormat(from, len - from, type);
                addHide(from, int(in.capturedLength()));
                from += int(in.capturedLength());
            }
    }

    // Lists and tasks (matched after any quote prefix)
    {
        const QString rest = text.mid(from);
        if (auto m = listRe.match(rest); m.hasMatch()) {
            const int markerStart = from + m.capturedStart(2);
            apply(markerStart, m.capturedLength(2), m_listMarker);
            const bool bullet = !m.captured(2).at(0).isDigit();
            if (m.capturedLength(4) > 0)
                addHide(markerStart, from + m.capturedEnd(0) - markerStart, 26);   // "- [ ] " -> checkbox
            else if (bullet)
                addHide(markerStart, from + m.capturedEnd(0) - markerStart, 18);   // "- " -> dot
            if (m.capturedLength(4) > 0) {
                const bool done = m.captured(5).compare(QLatin1String(" ")) != 0;
                const int boxStart = from + m.capturedStart(4);
                apply(boxStart, 3, done ? m_taskDone : m_taskOpen);
                if (done) {
                    const int textStart = from + m.capturedEnd(4);
                    apply(textStart, len - textStart, m_doneText);
                }
                highlightInline(text, from + int(m.capturedEnd(0)));
                markDue(text, from + int(m.capturedEnd(0)), done);
                return;
            }
            from += m.capturedEnd(0);
        }
    }

    highlightInline(text, from);
}

// How wide a due date's chip is: icon, text and padding (see DueChip.qml)
static int dueChipWidth(const QString &label, int baseSize)
{
    const int size = qMax(11, int(baseSize * 0.8 + 0.5));
    QFont f = QGuiApplication::font();
    f.setPixelSize(size);
    f.setWeight(QFont::Medium);
    return int(QFontMetricsF(f).horizontalAdvance(label)) + size + 25;
}

// A task's due date is coloured as written on the line being edited; on the
// others the view draws a chip in the space left for it
void MarkdownHighlighter::markDue(const QString &text, int from, bool done)
{
    const DueDate::Found due = DueDate::find(text.mid(from));
    if (!due.valid())
        return;
    const QDate today = QDate::currentDate();
    const QString state = DueDate::state(due.date, today, done);
    QTextCharFormat f = colored(state == QLatin1String("done") ? muted : state == QLatin1String("overdue") ? red
                                : state == QLatin1String("today") ? orange : blue);
    f.setFontStrikeOut(false);
    apply(from + due.start, due.length, f);
    if (due.dateAt > due.start)
        addHide(from + due.start, due.dateAt - due.start);
    addHide(from + due.dateAt, due.start + due.length - due.dateAt, dueChipWidth(DueDate::label(due.date, today), m_baseSize));
}

void MarkdownHighlighter::refreshDates()
{
    QTextDocument *doc = document();
    if (!doc)
        return;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        if (DueDate::find(b.text()).valid())
            rehighlightBlock(b);
    emit layoutChanged();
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
        addHide(m.capturedStart(1), m.capturedLength(1));
        addHide(m.capturedEnd(2), m.capturedLength(1));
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
        // live: [[Note|alias]] shows only "alias"
        const int bar = m.captured(2).indexOf(QLatin1Char('|'));
        addHide(m.capturedStart(1), m.capturedLength(1) + (bar >= 0 ? bar + 1 : 0));
        addHide(m.capturedStart(3), m.capturedLength(3));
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
        addHide(m.capturedStart(1), m.capturedLength(1));
        addHide(m.capturedStart(3), m.capturedEnd(5) - m.capturedStart(3));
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
            addHide(m.capturedStart(), markerLen);
            addHide(m.capturedEnd() - markerLen, markerLen);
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

// ---------------------------------------------------------------- live preview data

int MarkdownHighlighter::lineEnd(int pos) const
{
    const QTextBlock b = document() ? document()->findBlock(pos) : QTextBlock();
    return b.isValid() ? b.position() + b.length() - 1 : 0;
}

QString MarkdownHighlighter::lineBefore(int pos) const
{
    const QTextBlock b = document() ? document()->findBlock(pos) : QTextBlock();
    return b.isValid() ? b.text().left(pos - b.position()) : QString();
}

QVariantList MarkdownHighlighter::decorations(int first, int last) const
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
    static const QRegularExpression headingRe(QStringLiteral("^(#{1,6})\\s+(.*?)\\s*#*\\s*$"));
    static const QRegularExpression ruleRe(QStringLiteral("^ {0,3}([-*_])( *\\1){2,} *$"));
    static const QRegularExpression quoteRe(QStringLiteral("^(\\s*(?:>\\s?)+)"));
    static const QRegularExpression listRe(QStringLiteral("^(\\s*)([-*+]|\\d+[.)])(\\s+)(\\[( |x|X)\\]\\s)?"));
    static const QRegularExpression imageLineRe(
        QStringLiteral("^\\s*!(?:\\[\\[([^\\]|]+)(?:\\|[^\\]]*)?\\]\\]|\\[[^\\]]*\\]\\(([^)\\s]+)\\))\\s*$"));
    static const QSet<QString> exts{"png", "jpg", "jpeg", "gif", "webp", "bmp", "svg", "avif"};

    QVariantList out;
    QTextDocument *doc = document();
    if (!doc)
        return out;
    bool inFence = false, inFront = false;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const bool inView = b.position() + b.length() > first && b.position() <= last;
        // elsewhere only what decides how the lines in view are read
        if (!inView) {
            if (b.position() > last && !m_hasEmbeds)
                break;
            const QChar c = doc->characterAt(b.position());
            if (!inFront && c != QLatin1Char('`') && c != QLatin1Char('~') && c != QLatin1Char(' ') && c != QLatin1Char('\t')
                && c != QLatin1Char('!') && c != QLatin1Char('-'))
                continue;
        }
        const QString text = b.text();
        const int n = b.blockNumber();
        if (n == 0 && text.trimmed() == QLatin1String("---")) {
            inFront = true;
            continue;
        }
        if (inFront) {
            if (text.trimmed() == QLatin1String("---") || text.trimmed() == QLatin1String("..."))
                inFront = false;
            continue;
        }
        if (fenceRe.match(text).hasMatch()) {
            inFence = !inFence;
            continue;
        }
        if (inFence || m_hiddenBlocks.contains(n))
            continue;
        if (!inView && !text.contains(QLatin1String("![[")))
            continue;
        const int pos = b.position();
        // a line stays the same line when text before it changes
        const auto id = [&b](const char *type) { return QLatin1String(type) + QString::number(b.fragmentIndex()); };
        if (const auto m = headingRe.match(text); m.hasMatch()) {
            const QString key = QString::number(m.capturedLength(1)) + QLatin1Char('|') + m.captured(2).trimmed();
            out << QVariantMap{{"id", id("heading")}, {"type", "heading"}, {"pos", pos}, {"block", n}, {"key", key},
                               {"folded", m_folded.contains(key)}};
            continue;
        }
        if (ruleRe.match(text).hasMatch()) {
            out << QVariantMap{{"id", id("hr")}, {"type", "hr"}, {"pos", pos}, {"block", n}};
            continue;
        }
        if (const auto m = imageLineRe.match(text); m.hasMatch()) {
            const QString wiki = m.captured(1).trimmed();
            if (!wiki.isEmpty() && !exts.contains(QFileInfo(wiki).suffix().toLower()) && isNoteEmbed(wiki)) {
                out << QVariantMap{{"id", id("embed")}, {"type", "embed"}, {"pos", pos}, {"block", n}, {"target", wiki},
                                   {"h", m_embedHeights.value(wiki, 96)}};
                continue;
            }
            if (wiki.isEmpty() || exts.contains(QFileInfo(wiki).suffix().toLower())) {
                const QString spec = wiki.isEmpty() ? m.captured(2) : QStringLiteral("wiki:") + wiki;
                const QSize sz = imageSize(spec);
                const QString file = resolveImage(spec);
                if (sz.isValid() && !file.isEmpty())
                    out << QVariantMap{{"id", id("image")}, {"type", "image"}, {"pos", pos}, {"block", n},
                                       {"src", QUrl::fromLocalFile(file).toString()},
                                       {"w", sz.width()}, {"h", sz.height()}};
            }
            continue;
        }
        int from = 0;
        if (const auto m = quoteRe.match(text); m.hasMatch()) {
            if (b.userState() != InCallout && b.userState() != InCalloutFence)
                out << QVariantMap{{"id", id("quote")}, {"type", "quote"}, {"pos", pos}, {"block", n},
                               {"depth", m.captured(1).count(QLatin1Char('>'))}};
            from = m.capturedEnd(1);
        }
        if (const auto m = listRe.match(text.mid(from)); m.hasMatch()) {
            const int markerPos = pos + from + m.capturedStart(2);
            const DueDate::Found due = m.capturedLength(4) > 0 ? DueDate::find(text.mid(from + m.capturedEnd(0))) : DueDate::Found();
            if (due.valid()) {
                const QDate today = QDate::currentDate();
                const QString label = DueDate::label(due.date, today);
                out << QVariantMap{{"id", id("due")}, {"type", "due"}, {"pos", pos + from + int(m.capturedEnd(0)) + due.dateAt}, {"block", n},
                                   {"iso", due.date.toString(Qt::ISODate)}, {"label", label},
                                   {"state", DueDate::state(due.date, today, m.captured(5) != QLatin1String(" "))},
                                   {"w", dueChipWidth(label, m_baseSize)}};
            }
            if (m.capturedLength(4) > 0)
                out << QVariantMap{{"id", id("task")}, {"type", "task"}, {"pos", markerPos}, {"block", n},
                                   {"checked", m.captured(5) != QLatin1String(" ")},
                                   {"boxPos", pos + from + m.capturedStart(4) + 1}};
            else if (!m.captured(2).at(0).isDigit())
                out << QVariantMap{{"id", id("bullet")}, {"type", "bullet"}, {"pos", markerPos}, {"block", n}};
        }
    }
    // callouts: a card behind their lines
    if (!m_hasCallouts)
        return out;
    const QStringList lines = doc->toPlainText().split(QLatin1Char('\n'));
    const QVector<Callouts::Range> callouts = Callouts::find(lines);
    for (const Callouts::Range &c : callouts) {
        const QTextBlock begin = doc->findBlockByNumber(c.first);
        if (!begin.isValid() || m_hiddenBlocks.contains(c.first) || begin.position() > last)
            continue;
        const bool collapsed = c.collapsed(m_folded);
        const QTextBlock end = collapsed ? begin : doc->findBlockByNumber(c.last);
        if (end.position() + end.length() < first)
            continue;
        out << QVariantMap{{"id", QStringLiteral("callout%1").arg(begin.fragmentIndex())}, {"type", "callout"}, {"pos", begin.position()}, {"block", c.first},
                           {"start", begin.position()}, {"end", end.position() + end.length() - 1},
                           {"color", c.header.type.color}, {"icon", c.header.type.icon},
                           {"label", c.header.title.isEmpty() ? c.header.type.label : QString()},
                           {"key", c.header.fold.isNull() ? QString() : c.key}, {"collapsed", collapsed}};
    }
    return out;
}

void MarkdownHighlighter::setHideDone(bool on)
{
    if (on == m_hideDone)
        return;
    m_hideDone = on;
    applyFolds();
    emit hideDoneChanged();
}

bool MarkdownHighlighter::isDoneHidden(int pos) const
{
    return document() && m_doneHidden.contains(document()->findBlock(pos).blockNumber());
}

int MarkdownHighlighter::skipDone(int pos, bool forwards) const
{
    if (!isDoneHidden(pos))
        return -1;
    const QTextBlock from = document()->findBlock(pos);
    for (const bool ahead : {forwards, !forwards}) // the other way if there's nothing left
        for (QTextBlock b = ahead ? from.next() : from.previous(); b.isValid(); b = ahead ? b.next() : b.previous())
            if (!m_hiddenBlocks.contains(b.blockNumber()))
                return b.position() + qMin(pos - from.position(), b.length() - 1);
    return -1;
}

void MarkdownHighlighter::applyFolds()
{
    // Qt Quick's text renderer crashes on invisible blocks, so folded lines are
    // shrunk by the highlighter instead (see highlightBlock).
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
    static const QRegularExpression headingRe(QStringLiteral("^(#{1,6})\\s+(.*?)\\s*#*\\s*$"));
    QTextDocument *doc = document();
    if (!doc)
        return;
    QSet<int> hidden;
    if (m_live && !m_folded.isEmpty()) {
        bool inFence = false;
        int foldLevel = 0;
        for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
            const QString text = b.text();
            bool isHeading = false;
            int level = 0;
            QString key;
            if (fenceRe.match(text).hasMatch()) {
                inFence = !inFence;
            } else if (!inFence) {
                if (const auto m = headingRe.match(text); m.hasMatch()) {
                    isHeading = true;
                    level = m.capturedLength(1);
                    key = QString::number(level) + QLatin1Char('|') + m.captured(2).trimmed();
                }
            }
            if (isHeading && foldLevel > 0 && level <= foldLevel)
                foldLevel = 0;
            if (foldLevel > 0) {
                hidden.insert(b.blockNumber());
                continue;
            }
            if (isHeading && m_folded.contains(key))
                foldLevel = level;
        }
    }
    m_calloutHidden.clear();
    if (m_live) {
        const QStringList lines = doc->toPlainText().split(QLatin1Char('\n'));
        const QVector<Callouts::Range> callouts = Callouts::find(lines);
        for (const Callouts::Range &c : callouts)
            if (c.collapsed(m_folded))
                for (int n = c.first + 1; n <= c.last; ++n)
                    if (!hidden.contains(n)) {
                        hidden.insert(n);
                        m_calloutHidden.insert(n, c.key);
                    }
    }
    m_doneHidden.clear();
    if (m_live && m_hideDone) {
        m_doneHidden = NoteStore::doneLines(doc->toPlainText().split(QLatin1Char('\n')));
        m_doneHidden.subtract(hidden);
        // the line being edited stays until the caret leaves it
        m_doneHidden.remove(doc->findBlock(m_caret).blockNumber());
        hidden.unite(m_doneHidden);
    }
    if (hidden == m_hiddenBlocks)
        return;
    QSet<int> changed = hidden;
    changed.unite(m_hiddenBlocks);
    for (int n : std::as_const(hidden))
        if (m_hiddenBlocks.contains(n))
            changed.remove(n);
    m_hiddenBlocks = hidden;
    // as one change: otherwise the view lays everything out again for each line
    QTextCursor group(doc);
    group.beginEditBlock();
    collapseEmptyHidden();
    for (int n : std::as_const(changed)) {
        const QTextBlock b = doc->findBlockByNumber(n);
        if (b.isValid())
            rehighlightBlock(b);
    }
    group.endEditBlock();
    emit layoutChanged();
}

// The highlighter hides folded lines by shrinking their characters, but that
// still leaves a couple of pixels per line (and a blank line has no characters
// to shrink at all), which adds up under a long section. Hidden lines get a
// near-zero line height instead. That's a block format change, which through
// QTextCursor would land in the undo history (or, with undo switched off,
// wipe it), so it's made directly on the document's block table.
void MarkdownHighlighter::collapseEmptyHidden()
{
#ifndef MUISTIO_HAVE_GUI_PRIVATE
    return; // built without Qt's private headers: blank lines keep their height
#else
    static const int kCollapsed = QTextFormat::UserProperty + 41;
    QTextDocument *doc = document();
    if (!doc)
        return;
    QTextDocumentPrivate *d = QTextDocumentPrivate::get(doc);
    int from = -1, to = -1;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const bool want = m_hiddenBlocks.contains(b.blockNumber());
        QTextBlockFormat bf = b.blockFormat();
        const bool has = bf.boolProperty(kCollapsed);
        if (want == has)
            continue;
        if (want) {
            bf.setProperty(kCollapsed, true);
            bf.setLineHeight(0.01, QTextBlockFormat::FixedHeight);
        } else {
            bf.clearProperty(kCollapsed);
            bf.clearProperty(QTextFormat::LineHeight);
            bf.clearProperty(QTextFormat::LineHeightType);
        }
        QTextDocumentPrivate::block(b)->format = d->formatCollection()->indexForFormat(bf);
        if (from < 0)
            from = b.position();
        to = b.position() + b.length();
    }
    if (from < 0)
        return;
    // relayout the changed range; nothing is added to the undo stack
    d->beginEditBlock();
    d->documentChange(from, to - from);
    d->endEditBlock();
#endif
}

int MarkdownHighlighter::replaceRanges(const QVariantList &ranges, int caret)
{
    QTextDocument *doc = document();
    if (!doc || ranges.isEmpty())
        return -1;
    // back to front, so earlier positions stay valid
    QVector<QVariantMap> rs;
    for (const QVariant &v : ranges)
        rs << v.toMap();
    std::sort(rs.begin(), rs.end(), [](const QVariantMap &a, const QVariantMap &b) {
        return a.value("start").toInt() > b.value("start").toInt();
    });
    QTextCursor c(doc);
    // undo puts the caret back to where the cursor was when the block began
    c.setPosition(qBound(0, caret >= 0 ? caret : rs.last().value("start").toInt(), doc->characterCount() - 1));
    c.beginEditBlock();
    int shift = 0;
    for (const QVariantMap &r : std::as_const(rs)) {
        const int start = r.value("start").toInt();
        const int length = r.value("length").toInt();
        const QString rep = r.value("replacement").toString();
        if (start < 0 || start + length > doc->characterCount() - 1)
            continue;
        c.setPosition(start);
        c.setPosition(start + length, QTextCursor::KeepAnchor);
        c.insertText(rep);
        shift += rep.size() - length;
    }
    c.endEditBlock();
    const QVariantMap last = rs.first(); // highest start
    return last.value("start").toInt() + last.value("replacement").toString().size()
           + (shift - (last.value("replacement").toString().size() - last.value("length").toInt()));
}

namespace {
// a line's misspelled words, kept with the line
struct SpellData : QTextBlockUserData {
    QVector<QPair<int, int>> words; // start in block, length
};
} // namespace

// Words to check in a line of Markdown, minus everything that isn't prose
QVector<MarkdownHighlighter::Word> MarkdownHighlighter::misspelled(const QString &text, int caretInBlock,
                                                                bool *skippedAtCaret) const
{
    QVector<Word> out;
    SpellChecker *sc = SpellChecker::instance();
    if (!sc || !sc->active() || text.isEmpty())
        return out;
    static const QRegularExpression skipRe(QStringLiteral(
        "(`+)[^`]*?\\1"                                   // inline code
        "|\\b(?:https?|ftp|file)://\\S+|\\bwww\\.\\S+"       // URLs
        "|[\\w.+-]+@[\\w-]+\\.[\\w.-]+"                   // e-mail addresses
        "|\\]\\([^)\\n]*\\)"                              // link destinations
        "|\\[\\[[^\\]\\n]*\\]\\]"                           // [[wiki links]]
        "|(?<![\\w#&])#[\\p{L}\\p{N}_/-]+"                 // #tags
        "|<[^>\\n]+>"                                     // HTML tags
        "|\\[\\^[^\\]]*\\]"                                // footnote references
        "|^\\s*(?:[-*+]|\\d+[.)])\\s+\\[[ xX]\\]"           // task boxes
        "|^\\s*>\\s*\\[![^\\]\\n]*\\][+-]?"                   // callout types
    ));
    static const QRegularExpression wordRe(QStringLiteral("[\\p{L}][\\p{L}\\p{M}'\\x{2019}]*(?:-[\\p{L}\\p{M}]+)*"));
    QVector<bool> skip(text.size(), false);
    for (auto it = skipRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        for (int i = int(m.capturedStart()); i < m.capturedEnd(); ++i)
            skip[i] = true;
    }
    for (auto it = wordRe.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        int start = int(m.capturedStart());
        QString word = m.captured();
        // apostrophes around a word are quotes, not part of it
        while (word.endsWith(QLatin1Char('\'')) || word.endsWith(QChar(0x2019)))
            word.chop(1);
        const int end = start + int(word.size());
        if (word.size() < 2 || skip[start])
            continue;
        // glued to digits or underscores: an identifier, not a word
        if ((start > 0 && (text.at(start - 1).isDigit() || text.at(start - 1) == QLatin1Char('_')))
            || (end < text.size() && (text.at(end).isDigit() || text.at(end) == QLatin1Char('_'))))
            continue;
        // short all-caps words are acronyms (USB, HTML)
        if (word.size() <= 6 && word.toUpper() == word)
            continue;
        if (sc->isCorrect(word))
            continue;
        // the word being typed: marked once you move on
        if (m_typing && caretInBlock >= start && caretInBlock <= end) {
            if (skippedAtCaret)
                *skippedAtCaret = true;
            continue;
        }
        out.append({start, int(word.size())});
    }
    return out;
}

// not in code blocks, front matter or folded lines
bool MarkdownHighlighter::hasProse(int blockNumber, int state, int previousState) const
{
    return (state == Normal || state == InCallout) && previousState != InFence && previousState != InFrontMatter
        && previousState != InCalloutFence && !(m_live && m_hiddenBlocks.contains(blockNumber));
}

// Only the marks: the text's formatting doesn't depend on spelling
void MarkdownHighlighter::checkSpelling()
{
    QTextDocument *doc = document();
    if (!doc)
        return;
    int previous = -1;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (hasProse(b.blockNumber(), b.userState(), previous))
            markMisspelled(b, b.text());
        previous = b.userState();
    }
}

void MarkdownHighlighter::markMisspelled(QTextBlock b, const QString &text)
{
    int caretInBlock = -1;
    if (m_caret >= b.position() && m_caret <= b.position() + text.size())
        caretInBlock = m_caret - b.position();
    bool skipped = false;
    const QVector<Word> words = misspelled(text, caretInBlock, &skipped);
    if (skipped)
        m_skippedBlock = b.blockNumber();
    else if (m_skippedBlock == b.blockNumber())
        m_skippedBlock = -1;
    // remembered with the line, for the view to draw
    QVector<QPair<int, int>> list;
    for (const Word &w : words)
        list.append({w.start, w.length});
    auto *old = static_cast<SpellData *>(b.userData());
    if (!old ? !list.isEmpty() : old->words != list) {
        if (list.isEmpty()) {
            b.setUserData(nullptr);
        } else {
            auto *d = new SpellData;
            d->words = list;
            b.setUserData(d);
        }
        m_spellSignal.start();
    }
}

QVariantList MarkdownHighlighter::misspellings(int from, int to) const
{
    QVariantList out;
    QTextDocument *doc = document();
    if (!doc)
        return out;
    for (QTextBlock b = doc->findBlock(qMax(0, from)); b.isValid() && b.position() <= to; b = b.next())
        if (auto *d = static_cast<SpellData *>(b.userData()))
            for (int i = 0; i < d->words.size(); ++i)
                out << QVariantMap{{"id", QStringLiteral("%1.%2").arg(b.fragmentIndex()).arg(i)},
                                   {"pos", b.position() + d->words[i].first}, {"length", d->words[i].second}};
    return out;
}

void MarkdownHighlighter::setCaret(int pos)
{
    QTextDocument *doc = document();
    if (!doc)
        return;
    // typing = the text changed since the caret last moved
    const bool typing = doc->revision() != m_caretRevision;
    m_caretRevision = doc->revision();
    if (pos == m_caret && typing == m_typing)
        return;
    m_caret = pos;
    m_typing = typing;
    // a word left unmarked while it was typed: mark it now the caret moved on
    if (m_skippedBlock >= 0) {
        const QTextBlock b = doc->findBlockByNumber(m_skippedBlock);
        m_skippedBlock = -1;
        if (b.isValid())
            rehighlightBlock(b);
    }
    // started typing in a marked word: unmark it until it's done
    if (typing) {
        const QTextBlock b = doc->findBlock(pos);
        if (auto *d = static_cast<SpellData *>(b.userData()))
            for (const auto &w : d->words)
                if (pos - b.position() >= w.first && pos - b.position() <= w.first + w.second) {
                    rehighlightBlock(b);
                    break;
                }
    }
}

QVariantMap MarkdownHighlighter::misspelledAt(int pos) const
{
    QTextDocument *doc = document();
    if (!doc)
        return {};
    const QTextBlock b = doc->findBlock(pos);
    if (!b.isValid() || (b.userState() != Normal && b.userState() != InCallout))
        return {};
    for (const Word &w : misspelled(b.text(), -1)) {
        const int start = b.position() + w.start;
        if (pos >= start && pos <= start + w.length)
            return {{"start", start}, {"length", w.length}, {"word", b.text().mid(w.start, w.length)}};
    }
    return {};
}

void MarkdownHighlighter::replaceWord(int start, int length, const QString &with)
{
    replaceRanges({QVariantMap{{"start", start}, {"length", length}, {"replacement", with}}});
}

bool MarkdownHighlighter::isNoteEmbed(const QString &wiki) const
{
    if (!s_store || wiki.isEmpty())
        return false;
    const QString path = s_store->resolveWikiLink(wiki.section(QLatin1Char('#'), 0, 0).trimmed(), m_notePath);
    return !path.isEmpty() && path != m_notePath;
}

void MarkdownHighlighter::setEmbedHeight(const QString &target, int height)
{
    height = qBound(24, height, 4000);
    if (m_embedHeights.value(target, -1) == height)
        return;
    m_embedHeights.insert(target, height);
    QTextDocument *doc = document();
    if (!doc)
        return;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        if (b.text().contains(QStringLiteral("![[") + target))
            rehighlightBlock(b);
    emit layoutChanged();
}

QString MarkdownHighlighter::foldHiding(int pos) const
{
    static const QRegularExpression headingRe(QStringLiteral("^(#{1,6})\\s+(.*?)\\s*#*\\s*$"));
    QTextDocument *doc = document();
    if (!doc)
        return {};
    QTextBlock b = doc->findBlock(pos);
    if (!b.isValid() || !m_hiddenBlocks.contains(b.blockNumber()) || m_doneHidden.contains(b.blockNumber()))
        return {};
    if (m_calloutHidden.contains(b.blockNumber()))
        return m_calloutHidden.value(b.blockNumber());
    // walk back to the visible heading that folds this block
    for (QTextBlock p = b.previous(); p.isValid(); p = p.previous()) {
        if (m_hiddenBlocks.contains(p.blockNumber()))
            continue;
        if (const auto m = headingRe.match(p.text()); m.hasMatch())
            return QString::number(m.capturedLength(1)) + QLatin1Char('|') + m.captured(2).trimmed();
    }
    return {};
}
