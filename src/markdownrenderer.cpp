#include "markdownrenderer.h"
#include "notestore.h"
#include "colorscheme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QImageReader>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>
#include <QUrl>
#include <functional>

NoteStore *MarkdownRenderer::s_store = nullptr;

namespace {
// Current palette (Tokyo Night, or turned towards the wallpaper by ColorScheme)
QColor fg, fgDim, muted, blue, cyan, purple, green, orange, yellow, surface, codeBg, quoteBg, outline,
    boxBorder, bgColor;

QColor alpha(QColor c, int a)
{
    c.setAlpha(a);
    return c;
}

// light colours for printing (in the spirit of Tokyo Night Light)
void loadLightColors()
{
    fg = QColor("#343b58");
    fgDim = QColor("#4c505e");
    muted = QColor("#8990a8");
    blue = QColor("#2e5cb8");
    cyan = QColor("#0f6b8a");
    purple = QColor("#6a4caf");
    green = QColor("#3f6d2a");
    orange = QColor("#a0521c");
    yellow = QColor("#8f5e15");
    surface = QColor("#eef0f6");
    codeBg = QColor("#f3f4f8");
    outline = QColor("#c9cddc");
    boxBorder = QColor("#8990a8");
    bgColor = QColor("#ffffff");
    quoteBg = alpha(purple, 18);
}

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
    surface = ColorScheme::color("surfaceHigh", "#24283b");
    codeBg = ColorScheme::color("bgDark", "#16161e");
    outline = ColorScheme::color("outline", "#3b4261");
    boxBorder = ColorScheme::color("textMuted", "#737aa2");
    bgColor = ColorScheme::color("bg", "#1a1b26");
    quoteBg = alpha(purple, 22);
}

const QStringList monoFamilies{QStringLiteral("JetBrains Mono"), QStringLiteral("Fira Code"),
                               QStringLiteral("Source Code Pro"), QStringLiteral("Hack"),
                               QStringLiteral("DejaVu Sans Mono"), QStringLiteral("monospace")};

// Private-use characters mark spans the Markdown importer doesn't know about.
const QChar kMarkOpen(0xE000), kMarkClose(0xE001), kTagOpen(0xE002), kTagClose(0xE003);

enum SentinelKind { Highlight, Tag };

const int kTaskProperty = QTextFormat::UserProperty + 1; // 0 = open, 1 = done
const int kHeadingProperty = QTextFormat::UserProperty + 2; // source heading ordinal
const QChar kHeadOpen(0xE004), kHeadClose(0xE005);
const QChar kLineBreak(0xE006); // line break inside a list item
const QChar kQuoteSplit(0xE007); // keeps two quotes separated by a blank line apart
const QChar kEmbedOpen(0xE008), kEmbedPath(0xE009); // embedded note: open line carries its path
const QChar kEmbedClose(0xE00A);
const QChar kTaskOpen(0xE00B), kTaskClose(0xE00C); // source ordinal of a task
const int kTaskOrdinal = QTextFormat::UserProperty + 3;
const int kEmbedFrame = QTextFormat::UserProperty + 4;

bool isEmbedFrame(const QTextFrame *f)
{
    return f && f->format().boolProperty(kEmbedFrame);
}

// fold chevrons (right = folded, down = open), drawn at 3x
QString chevronUrl(bool folded)
{
    static QHash<QString, QString> urls;
    const QString key = QStringLiteral("%1-%2-%3").arg(folded).arg(blue.name().mid(1), muted.name().mid(1));
    QString &url = urls[key];
    if (!url.isEmpty())
        return url;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    const QString path = dir + QStringLiteral("/fold-%1.png").arg(key);
    if (!QFileInfo::exists(path)) {
        const int s = 54;
        QImage img(s, s, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        QPen pen(folded ? blue : muted, 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        QPainterPath c;
        if (folded) {
            c.moveTo(21, 13); c.lineTo(35, 27); c.lineTo(21, 41);
        } else {
            c.moveTo(13, 21); c.lineTo(27, 35); c.lineTo(41, 21);
        }
        p.drawPath(c);
        p.end();
        img.save(path);
    }
    url = QUrl::fromLocalFile(path).toString();
    return url;
}

// M3-style checkbox images (drawn at 3x for HiDPI), cached on disk for the TextEdit
QString checkboxUrl(bool checked)
{
    static QHash<QString, QString> urls;
    const QString key = QStringLiteral("%1-%2-%3-%4").arg(checked).arg(blue.name().mid(1), bgColor.name().mid(1), boxBorder.name().mid(1));
    QString &url = urls[key];
    if (!url.isEmpty())
        return url;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    const QString path = dir + QStringLiteral("/checkbox-%1.png").arg(key);
    if (!QFileInfo::exists(path)) {
        const int s = 54; // 18px * 3
        QImage img(s, s, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF box(4.5, 4.5, s - 9, s - 9);
        if (checked) {
            p.setPen(Qt::NoPen);
            p.setBrush(blue);
            p.drawRoundedRect(box, 13, 13);
            QPen pen(bgColor, 6.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            QPainterPath tick;
            tick.moveTo(15, 28);
            tick.lineTo(23.5, 36.5);
            tick.lineTo(39.5, 18.5);
            p.drawPath(tick);
        } else {
            p.setPen(QPen(boxBorder, 5));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(box.adjusted(1.5, 1.5, -1.5, -1.5), 11, 11);
        }
        p.end();
        img.save(path);
    }
    url = QUrl::fromLocalFile(path).toString();
    return url;
}

QString replaceAll(const QString &s, const QRegularExpression &re,
                   const std::function<QString(const QRegularExpressionMatch &)> &fn)
{
    QString out;
    int last = 0;
    for (auto it = re.globalMatch(s); it.hasNext();) {
        const auto m = it.next();
        out += s.mid(last, m.capturedStart() - last);
        out += fn(m);
        last = m.capturedEnd();
    }
    out += s.mid(last);
    return out;
}

QString escapeLinkText(QString t)
{
    t.replace(QLatin1Char('['), QStringLiteral("\\["));
    t.replace(QLatin1Char(']'), QStringLiteral("\\]"));
    return t;
}

bool isImageName(const QString &name)
{
    static const QSet<QString> exts{"png", "jpg", "jpeg", "gif", "webp", "bmp", "svg", "avif"};
    return exts.contains(QFileInfo(name).suffix().toLower());
}

bool isCodeBlock(const QTextBlock &b)
{
    const QTextBlockFormat bf = b.blockFormat();
    return bf.hasProperty(QTextFormat::BlockCodeFence) || bf.hasProperty(QTextFormat::BlockCodeLanguage)
        || (bf.nonBreakableLines() && b.charFormat().fontFixedPitch());
}

QTextCharFormat colored(const QColor &c)
{
    QTextCharFormat f;
    f.setForeground(c);
    return f;
}

struct Span {
    int start;
    int length;
    QTextCharFormat fmt;
};

// A small language-agnostic highlighter for fenced code.
void highlightCode(const QString &line, int offset, const QString &lang, QVector<Span> &out)
{
    static const QSet<QString> keywords{
        "if", "else", "elif", "for", "while", "do", "return", "break", "continue", "switch", "case",
        "default", "class", "struct", "enum", "union", "public", "private", "protected", "static",
        "const", "constexpr", "let", "var", "function", "fn", "def", "import", "from", "export", "new",
        "delete", "try", "catch", "except", "finally", "throw", "raise", "async", "await", "yield",
        "in", "of", "is", "not", "and", "or", "true", "false", "null", "nullptr", "None", "True",
        "False", "void", "int", "float", "double", "bool", "char", "auto", "using", "namespace",
        "template", "typename", "self", "this", "super", "lambda", "with", "as", "pub", "mut", "impl",
        "trait", "match", "where", "package", "interface", "extends", "implements", "then", "fi",
        "done", "esac", "local", "readonly", "property", "signal", "type", "go", "defer", "virtual",
        "override", "final", "unsigned", "long", "short", "string", "echo", "export", "sudo"};
    static const QRegularExpression wordRe(QStringLiteral("\\b[A-Za-z_][A-Za-z0-9_]*\\b"));
    static const QRegularExpression numRe(QStringLiteral("\\b(0x[0-9a-fA-F]+|\\d+(\\.\\d+)?)\\b"));
    static const QRegularExpression strRe(QStringLiteral("\"(?:[^\"\\\\]|\\\\.)*\"|'(?:[^'\\\\]|\\\\.)*'|`[^`]*`"));
    static const QRegularExpression callRe(QStringLiteral("\\b([A-Za-z_][A-Za-z0-9_]*)(?=\\s*\\()"));

    const QString l = lang.toLower();
    const bool hashComments = QStringList{"py", "python", "sh", "bash", "zsh", "fish", "shell", "yaml",
                                          "yml", "toml", "ini", "conf", "ruby", "rb", "perl", "r",
                                          "make", "makefile", "cmake", "dockerfile", "nix"}.contains(l);
    const bool dashComments = QStringList{"sql", "lua", "haskell", "hs"}.contains(l);

    QVector<bool> taken(line.size(), false);
    auto add = [&](int s, int n, const QTextCharFormat &f) {
        for (int i = s; i < s + n; ++i)
            if (taken[i])
                return;
        for (int i = s; i < s + n; ++i)
            taken[i] = true;
        out.append({offset + s, n, f});
    };

    QTextCharFormat strFmt = colored(green);
    QTextCharFormat numFmt = colored(orange);
    QTextCharFormat kwFmt = colored(purple);
    QTextCharFormat fnFmt = colored(blue);
    QTextCharFormat commentFmt = colored(muted);
    commentFmt.setFontItalic(true);

    // strings first so comment markers inside strings are ignored
    QVector<QPair<int, int>> strings;
    for (auto it = strRe.globalMatch(line); it.hasNext();) {
        const auto m = it.next();
        strings.append({m.capturedStart(), m.capturedLength()});
    }
    auto inString = [&](int pos) {
        for (const auto &s : strings)
            if (pos >= s.first && pos < s.first + s.second)
                return true;
        return false;
    };

    int commentAt = -1;
    QStringList markers;
    if (hashComments)
        markers << QStringLiteral("#");
    else if (dashComments)
        markers << QStringLiteral("--");
    else
        markers << QStringLiteral("//") << QStringLiteral("#!");
    for (const QString &mk : markers) {
        for (int i = line.indexOf(mk); i >= 0; i = line.indexOf(mk, i + 1)) {
            if (!inString(i)) {
                if (commentAt < 0 || i < commentAt)
                    commentAt = i;
                break;
            }
        }
    }
    if (commentAt >= 0)
        add(commentAt, line.size() - commentAt, commentFmt);
    for (const auto &s : strings)
        if (commentAt < 0 || s.first < commentAt)
            add(s.first, s.second, strFmt);
    for (auto it = callRe.globalMatch(line); it.hasNext();) {
        const auto m = it.next();
        if (!keywords.contains(m.captured(1)))
            add(m.capturedStart(1), m.capturedLength(1), fnFmt);
    }
    for (auto it = wordRe.globalMatch(line); it.hasNext();) {
        const auto m = it.next();
        if (keywords.contains(m.captured()))
            add(m.capturedStart(), m.capturedLength(), kwFmt);
    }
    for (auto it = numRe.globalMatch(line); it.hasNext();) {
        const auto m = it.next();
        add(m.capturedStart(), m.capturedLength(), numFmt);
    }
}
} // namespace

MarkdownRenderer::MarkdownRenderer(QObject *parent)
    : QObject(parent)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &MarkdownRenderer::render);
    // follow wallpaper colours (re-render once the fade has settled)
    if (ColorScheme *cs = ColorScheme::instance())
        connect(cs, &ColorScheme::colorsChanged, this, [this] { m_timer.start(150); });
}

void MarkdownRenderer::setTextDocument(QQuickTextDocument *doc)
{
    if (doc == m_quickDoc)
        return;
    m_quickDoc = doc;
    m_timer.start(0);
    emit textDocumentChanged();
}

void MarkdownRenderer::setMarkdown(const QString &md)
{
    if (md == m_markdown)
        return;
    m_markdown = md;
    m_timer.start(0);
    emit markdownChanged();
}

void MarkdownRenderer::setNotePath(const QString &p)
{
    if (p == m_notePath)
        return;
    m_notePath = p;
    m_timer.start(0);
    emit notePathChanged();
}

void MarkdownRenderer::setBaseFontSize(int px)
{
    if (px == m_baseSize || px <= 0)
        return;
    m_baseSize = px;
    m_timer.start(0);
    emit baseFontSizeChanged();
}

void MarkdownRenderer::setFolded(const QStringList &keys)
{
    if (keys == m_folded)
        return;
    m_folded = keys;
    m_timer.start(0);
    emit foldedChanged();
}

void MarkdownRenderer::setContentWidth(qreal w)
{
    if (qFuzzyCompare(w, m_width) || w <= 0)
        return;
    m_width = w;
    if (!m_timer.isActive())
        m_timer.start(150); // only image sizes depend on this
    emit contentWidthChanged();
}

// ---------------------------------------------------------------- preprocess

QString MarkdownRenderer::transformInline(const QString &segment, const QString &fromPath) const
{
    static const QRegularExpression embedRe(QStringLiteral("!\\[\\[([^\\]|\\n]+?)(?:\\|([^\\]\\n]*))?\\]\\]"));
    static const QRegularExpression wikiRe(
        QStringLiteral("\\[\\[([^\\[\\]|#\\n]*)(#[^\\[\\]|\\n]*)?(?:\\|([^\\]\\n]+))?\\]\\]"));
    static const QRegularExpression imageRe(QStringLiteral("!\\[([^\\]\\n]*)\\]\\(([^)\\s]+)(\\s+\"[^\"]*\")?\\)"));
    static const QRegularExpression markRe(QStringLiteral("==(?=\\S)(.+?)(?<=\\S)=="));
    static const QRegularExpression tagRe(QStringLiteral("(?<![\\w#&/(\\]])#([\\p{L}_][\\p{L}\\p{N}_/-]*)"));

    QString s = segment;

    // ![[image.png]] / ![[Note]]
    s = replaceAll(s, embedRe, [&fromPath](const QRegularExpressionMatch &m) {
        const QString name = m.captured(1).trimmed();
        if (isImageName(name)) {
            const QString path = s_store ? s_store->findFile(name, fromPath) : QString();
            if (path.isEmpty())
                return QStringLiteral("*%1*").arg(tr("Missing image: %1").arg(name));
            return QStringLiteral("![%1](%2)")
                .arg(escapeLinkText(name), QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded));
        }
        return QStringLiteral("[%1](wiki:%2)")
            .arg(escapeLinkText(name), QString::fromUtf8(QUrl::toPercentEncoding(name)));
    });

    // [[Note#Heading|Alias]]
    s = replaceAll(s, wikiRe, [](const QRegularExpressionMatch &m) {
        const QString target = m.captured(1).trimmed();
        const QString heading = m.captured(2);
        QString text = m.captured(3).trimmed();
        if (text.isEmpty()) {
            text = target;
            if (!heading.isEmpty())
                text += (target.isEmpty() ? QString() : QStringLiteral(" › ")) + heading.mid(1);
        }
        return QStringLiteral("[%1](wiki:%2)")
            .arg(escapeLinkText(text), QString::fromUtf8(QUrl::toPercentEncoding(target + heading)));
    });

    // relative image paths -> absolute file URLs
    s = replaceAll(s, imageRe, [&fromPath](const QRegularExpressionMatch &m) {
        const QString dest = m.captured(2);
        if (QUrl(dest).scheme().size() > 1 || !s_store)
            return m.captured(0);
        const QString path = s_store->resolveRelative(dest, fromPath);
        if (!QFileInfo(path).isFile())
            return m.captured(0);
        return QStringLiteral("![%1](%2)").arg(m.captured(1),
                                                QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded));
    });

    s = replaceAll(s, markRe, [](const QRegularExpressionMatch &m) {
        return kMarkOpen + m.captured(1) + kMarkClose;
    });

    // tags, but not inside link destinations "(...)"
    QString out;
    int depth = 0;
    int last = 0;
    for (auto it = tagRe.globalMatch(s); it.hasNext();) {
        const auto m = it.next();
        for (int i = last; i < m.capturedStart(); ++i) {
            if (s[i] == QLatin1Char('('))
                ++depth;
            else if (s[i] == QLatin1Char(')') && depth > 0)
                --depth;
        }
        out += s.mid(last, m.capturedStart() - last);
        out += depth > 0 ? m.captured(0) : (kTagOpen + m.captured(0) + kTagClose);
        last = m.capturedEnd();
    }
    out += s.mid(last);
    return out;
}

// A line that is only ![[Note]] or ![[Note#Heading]] shows that note (or that
// section of it) in place. Embedded notes don't embed further notes: those
// stay links, which also stops a note from embedding itself in a loop.
QStringList MarkdownRenderer::expandEmbeds(const QStringList &lines) const
{
    static const QRegularExpression lineRe(
        QStringLiteral("^\\s*!\\[\\[([^\\]|#\\n]+)(#[^\\]|\\n]*)?(?:\\|[^\\]\\n]*)?\\]\\]\\s*$"));
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```+|~~~+)"));
    static const QRegularExpression headingRe(QStringLiteral("^ {0,3}(#{1,6})\\s+(.*?)\\s*#*\\s*$"));
    if (!s_store)
        return lines;
    QStringList out;
    bool inFence = false;
    for (const QString &line : lines) {
        if (fenceRe.match(line).hasMatch())
            inFence = !inFence;
        const auto m = inFence ? QRegularExpressionMatch() : lineRe.match(line);
        if (!m.hasMatch() || isImageName(m.captured(1).trimmed())) {
            out << line;
            continue;
        }
        const QString name = m.captured(1).trimmed();
        const QString heading = m.captured(2).mid(1).trimmed();
        const QString path = s_store->resolveWikiLink(name, m_notePath);
        QFile f(path);
        if (path.isEmpty() || path == m_notePath || !f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            out << line; // missing note: stays a (dimmed) link
            continue;
        }
        QStringList body = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
        // drop front matter
        if (!body.isEmpty() && body.first().trimmed() == QLatin1String("---"))
            for (int j = 1; j < body.size(); ++j)
                if (body[j].trimmed() == QLatin1String("---") || body[j].trimmed() == QLatin1String("...")) {
                    body = body.mid(j + 1);
                    break;
                }
        // just one section: from its heading to the next heading of the same or a higher level
        if (!heading.isEmpty()) {
            int from = -1, level = 0, to = body.size();
            bool fence = false;
            for (int j = 0; j < body.size(); ++j) {
                if (fenceRe.match(body[j]).hasMatch()) {
                    fence = !fence;
                    continue;
                }
                const auto hm = fence ? QRegularExpressionMatch() : headingRe.match(body[j]);
                if (!hm.hasMatch())
                    continue;
                if (from < 0 && hm.captured(2).compare(heading, Qt::CaseInsensitive) == 0) {
                    from = j + 1; // the heading itself is in the card's title
                    level = hm.captured(1).size();
                } else if (from >= 0 && hm.captured(1).size() <= level) {
                    to = j;
                    break;
                }
            }
            if (from < 0) {
                out << line; // no such heading
                continue;
            }
            body = body.mid(from, to - from);
        }
        while (!body.isEmpty() && body.first().trimmed().isEmpty())
            body.removeFirst();
        while (!body.isEmpty() && body.last().trimmed().isEmpty())
            body.removeLast();

        const QString title = heading.isEmpty() ? QFileInfo(path).completeBaseName()
                                                : QFileInfo(path).completeBaseName() + QStringLiteral(" › ") + heading;
        const QString target = heading.isEmpty() ? name : name + QLatin1Char('#') + heading;
        out << kEmbedOpen + path + kEmbedPath
                   + QStringLiteral("[%1](wiki:%2)").arg(escapeLinkText(title),
                                                        QString::fromUtf8(QUrl::toPercentEncoding(target)));
        out << QString();
        if (body.isEmpty())
            out << QStringLiteral("*%1*").arg(tr("Empty note"));
        out << body;
        out << QString(kEmbedClose);
    }
    return out;
}

QString MarkdownRenderer::preprocess(const QString &md)
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```+|~~~+)"));
    static const QRegularExpression codeSpanRe(QStringLiteral("(`+)(.+?)\\1"));
    static const QRegularExpression atxRe(QStringLiteral("^( {0,3}#{1,6})(\\s+)(.*?)\\s*#*\\s*$"));
    static const QRegularExpression setext1(QStringLiteral("^ {0,3}=+\\s*$"));
    static const QRegularExpression setext2(QStringLiteral("^ {0,3}-+\\s*$"));
    static const QRegularExpression listOrQuote(QStringLiteral("^\\s*([-*+>]|\\d+[.)])\\s"));

    QStringList lines = md.split(QLatin1Char('\n'));
    m_headingKeys.clear();

    // Pass 1: find headings (same rules as the outline), mark them, and drop
    // the content under folded ones.
    {
        int start = 0;
        if (!lines.isEmpty() && lines.first().trimmed() == QLatin1String("---"))
            for (int j = 1; j < lines.size(); ++j)
                if (lines[j].trimmed() == QLatin1String("---") || lines[j].trimmed() == QLatin1String("...")) {
                    start = j + 1;
                    break;
                }
        // tasks are numbered like NoteStore::taskCharPos numbers them, so a
        // click maps to the right line even with folds and embeds around
        static const QRegularExpression taskRe(
            QStringLiteral("^(\\s*(?:>\\s?)*(?:[-*+]|\\d+[.)])\\s+\\[(?: |x|X)\\])(?=\\s|$)"));
        int taskOrdinal = 0;
        for (int i = 0; i < start; ++i)
            if (taskRe.match(lines[i]).hasMatch())
                ++taskOrdinal;
        QStringList kept = lines.mid(0, start);
        bool inFence = false;
        int foldLevel = 0; // >0 while skipping content under a folded heading
        for (int i = start; i < lines.size(); ++i) {
            QString line = lines[i];
            if (!fenceRe.match(line).hasMatch() && !inFence) {
                if (const auto tm = taskRe.match(line); tm.hasMatch()) {
                    const int n = taskOrdinal++;
                    if (foldLevel == 0)
                        line = tm.captured(1) + QLatin1Char(' ') + kTaskOpen + QString::number(n) + kTaskClose
                               + line.mid(tm.capturedEnd()).trimmed().prepend(QLatin1Char(' '));
                }
            }
            int level = 0;
            QString text;
            bool setext = false;
            if (fenceRe.match(line).hasMatch()) {
                inFence = !inFence;
            } else if (!inFence) {
                if (const auto m = atxRe.match(line); m.hasMatch()) {
                    level = m.captured(1).trimmed().size();
                    text = m.captured(3);
                } else if (i + 1 < lines.size() && !line.trimmed().isEmpty() && !listOrQuote.match(line).hasMatch()
                           && (i == start || lines[i - 1].trimmed().isEmpty())) {
                    if (setext1.match(lines[i + 1]).hasMatch())
                        level = 1;
                    else if (setext2.match(lines[i + 1]).hasMatch())
                        level = 2;
                    if (level > 0) {
                        text = line.trimmed();
                        setext = true;
                    }
                }
            }
            if (level > 0) {
                const int ordinal = m_headingKeys.size();
                const QString key = QString::number(level) + QLatin1Char('|') + text.trimmed();
                m_headingKeys << key;
                if (foldLevel > 0 && level <= foldLevel)
                    foldLevel = 0;
                if (foldLevel > 0) {
                    if (setext)
                        ++i;
                    continue; // nested heading inside a folded section
                }
                const QString marker = kHeadOpen + QString::number(ordinal) + kHeadClose + QLatin1Char(' ');
                if (setext) {
                    kept << marker + line.trimmed() << lines[i + 1];
                    ++i;
                } else {
                    const auto m = atxRe.match(line);
                    kept << m.captured(1) + QLatin1Char(' ') + marker + m.captured(3);
                }
                if (m_folded.contains(key))
                    foldLevel = level;
                continue;
            }
            if (foldLevel > 0)
                continue;
            kept << line;
        }
        lines = kept;
    }

    lines = expandEmbeds(lines);

    // YAML front matter -> shown as a yaml code block
    if (!lines.isEmpty() && lines.first().trimmed() == QLatin1String("---")) {
        for (int i = 1; i < lines.size(); ++i) {
            if (lines[i].trimmed() == QLatin1String("---") || lines[i].trimmed() == QLatin1String("...")) {
                lines[0] = QStringLiteral("```yaml");
                lines[i] = QStringLiteral("```");
                break;
            }
        }
    }

    static const QRegularExpression listItemRe(QStringLiteral("^\\s*([-*+]|\\d+[.)])\\s"));
    QStringList out;
    out.reserve(lines.size());
    bool inFence = false;
    bool inList = false;
    bool lastWasQuote = false;
    bool blankSince = false;
    QChar fenceChar;
    QString fromPath = m_notePath; // links in an embedded note are relative to it
    for (int li = 0; li < lines.size(); ++li) {
        QString line = lines[li];
        if (line.startsWith(kEmbedOpen)) {
            const int sep = line.indexOf(kEmbedPath);
            fromPath = line.mid(1, sep - 1);
            out << QString() << kEmbedOpen + line.mid(sep + 1) << QString();
            inList = false;
            continue;
        }
        if (line == QString(kEmbedClose)) {
            if (inFence) {
                out << QString(fenceChar).repeated(3); // unclosed fence in the embedded note
                inFence = false;
            }
            fromPath = m_notePath;
            out << QString() << line << QString();
            inList = false;
            continue;
        }
        const auto fm = fenceRe.match(line);
        if (fm.hasMatch()) {
            const QChar c = fm.captured(1).at(0);
            if (!inFence) {
                inFence = true;
                fenceChar = c;
            } else if (c == fenceChar) {
                inFence = false;
            }
            out << line;
            continue;
        }
        if (inFence) {
            out << line;
            continue;
        }
        // two quotes with a blank line between them stay two quotes (Qt would merge them)
        const bool isQuote = line.trimmed().startsWith(QLatin1Char('>'));
        if (line.trimmed().isEmpty()) {
            blankSince = true;
        } else {
            if (isQuote && lastWasQuote && blankSince)
                out << QString(kQuoteSplit) << QString();
            lastWasQuote = isQuote;
            blankSince = false;
        }

        // transform only outside inline code spans
        QString result;
        // Obsidian-style: a single newline is a line break (trailing "  ").
        // Inside a list item Qt's importer would turn that into a new list entry
        // (with its own bullet/checkbox), so use an inline <br> there instead.
        // A line starting at the left edge right after a list starts a new paragraph
        // (standard Markdown would fold it into the last item: "lazy continuation").
        // Indent it to keep it inside the item.
        if (inList && !line.trimmed().isEmpty() && !listItemRe.match(line).hasMatch() && !line.at(0).isSpace()) {
            out << QString();
            inList = false;
        }
        if (listItemRe.match(line).hasMatch())
            inList = true;
        else if (line.trimmed().isEmpty())
            inList = false;
        const bool hardBreak = !m_strict && !line.trimmed().isEmpty() && !line.endsWith(QLatin1String("  "))
                               && !line.endsWith(QLatin1Char('\\'));
        const QString next = li + 1 < lines.size() ? lines[li + 1] : QString();
        const bool breakInList = inList && !next.trimmed().isEmpty() && !listItemRe.match(next).hasMatch()
                                 && next.at(0).isSpace() && !next.trimmed().startsWith(QLatin1Char('#'));
        int last = 0;
        for (auto it = codeSpanRe.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            result += transformInline(line.mid(last, m.capturedStart() - last), fromPath);
            result += m.captured(0);
            last = m.capturedEnd();
        }
        result += transformInline(line.mid(last), fromPath);
        if (hardBreak)
            result += breakInList ? QString(kLineBreak) : QStringLiteral("  ");
        out << result;
    }
    return out.join(QLatin1Char('\n'));
}

// ---------------------------------------------------------------- styling

void MarkdownRenderer::applySentinels(QTextDocument *doc, QChar open, QChar close, int kind) const
{
    QTextCharFormat fmt;
    if (kind == Highlight) {
        fmt.setForeground(yellow);
        fmt.setBackground(alpha(yellow, 50));
    } else {
        fmt.setForeground(cyan);
        fmt.setBackground(alpha(cyan, 30));
    }

    int from = 0;
    while (true) {
        QTextCursor a = doc->find(QString(open), from);
        if (a.isNull())
            break;
        QTextCursor b = doc->find(QString(close), a.position());
        if (b.isNull()) {
            a.removeSelectedText();
            continue;
        }
        QTextCursor span(doc);
        span.setPosition(a.position());
        span.setPosition(b.selectionStart(), QTextCursor::KeepAnchor);
        QTextCharFormat f = fmt;
        if (kind == Tag) {
            QString t = span.selectedText();
            while (t.startsWith(QLatin1Char('#')))
                t.remove(0, 1);
            f.setAnchor(true);
            f.setAnchorHref(QStringLiteral("tag:") + t);
        }
        span.mergeCharFormat(f);
        b.removeSelectedText();
        from = a.selectionStart();
        a.removeSelectedText();
    }
}

void MarkdownRenderer::style(QTextDocument *doc) const
{
    const QColor headingColors[7] = {fg, blue, purple, cyan, green, yellow, orange};
    const double headingScale[7] = {1.0, 1.75, 1.45, 1.25, 1.12, 1.0, 1.0};

    QVector<Span> spans;
    QTextCursor cur(doc);
    cur.beginEditBlock();

    // embedded notes: everything between the open and close markers goes in a
    // frame; the view draws the card behind it (see embedRanges)
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (!b.text().startsWith(kEmbedOpen))
            continue;
        QTextBlock last = b, close = b.next();
        while (close.isValid() && close.text() != QString(kEmbedClose)) {
            last = close;
            close = close.next();
        }
        QTextCursor m(doc);
        m.setPosition(b.position());
        m.deleteChar(); // the open marker
        QTextCharFormat title;
        title.setFontWeight(QFont::DemiBold);
        title.setProperty(QTextFormat::FontPixelSize, qMax(11, int(m_baseSize * 0.85)));
        m.setPosition(b.position());
        m.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
        m.mergeCharFormat(title);
        QTextBlockFormat tb = b.blockFormat();
        tb.setBottomMargin(6);
        m.setBlockFormat(tb);
        if (close.isValid()) {
            QTextCursor c(close);
            c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            c.removeSelectedText(); // leaves an empty line, collapsed below
        }
        QTextFrameFormat ff;
        ff.setProperty(kEmbedFrame, true);
        if (m_export)
            ff.setBackground(surface); // the view draws a card; an export needs its own
        ff.setPadding(14);
        ff.setTopMargin(8);
        ff.setBottomMargin(16);
        ff.setLeftMargin(0);
        ff.setBorder(0);
        QTextCursor fc(doc);
        fc.setPosition(b.position());
        fc.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        QTextFrame *frame = fc.insertFrame(ff);
        b = frame->lastCursorPosition().block();
    }

    bool prevCode = false;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QTextBlockFormat bf = b.blockFormat();
        const int start = b.position();
        const int len = b.length() - 1;
        QTextCursor bc(doc);
        bc.setPosition(start);
        bc.setPosition(start + len, QTextCursor::KeepAnchor);

        const int level = bf.headingLevel();
        const bool code = isCodeBlock(b);
        const bool nextCode = b.next().isValid() && isCodeBlock(b.next());

        const bool inTable = qobject_cast<QTextTable *>(doc->frameAt(start)) != nullptr;
        if (len == 0 && !code && !b.textList() && !inTable) {
            // empty spacer paragraphs from the importer: collapse them
            bf.setTopMargin(0);
            bf.setBottomMargin(0);
            bf.setLineHeight(1, QTextBlockFormat::FixedHeight);
        } else if (level > 0) {
            QTextCharFormat cf = colored(headingColors[qBound(1, level, 6)]);
            cf.setFontWeight(QFont::Bold);
            cf.setProperty(QTextFormat::FontPixelSize, int(m_baseSize * headingScale[qBound(1, level, 6)] + 0.5));
            bc.mergeCharFormat(cf);
            bf.setTopMargin(level <= 2 ? 22 : 16);
            bf.setBottomMargin(8);
            bf.setLineHeight(115, QTextBlockFormat::ProportionalHeight);
        } else if (code) {
            QTextCharFormat cf = colored(fgDim);
            cf.setFontFamilies(monoFamilies);
            cf.setFontFixedPitch(true);
            cf.setProperty(QTextFormat::FontPixelSize, int(m_baseSize * 0.9 + 0.5));
            bc.mergeCharFormat(cf);
            bf.setLeftMargin(0);
            bf.setTopMargin(0);
            bf.setBottomMargin(0);
            bf.setLineHeight(135, QTextBlockFormat::ProportionalHeight);
            highlightCode(b.text(), start, bf.stringProperty(QTextFormat::BlockCodeLanguage), spans);
        } else {
            bf.setLineHeight(140, QTextBlockFormat::ProportionalHeight);
            if (bf.hasProperty(QTextFormat::BlockQuoteLevel) && bf.intProperty(QTextFormat::BlockQuoteLevel) > 0) {
                QTextCharFormat cf = colored(fgDim);
                cf.setFontItalic(true);
                bc.mergeCharFormat(cf);
                bf.setLeftMargin(0);
                bf.setIndent(0);
                bf.setTopMargin(2);
                bf.setBottomMargin(2);
            }
            // Qt's importer can leave a stale task marker on the paragraph after a
            // list; only real list items are tasks.
            if (!b.textList() && bf.marker() != QTextBlockFormat::MarkerType::NoMarker)
                bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
            if (b.textList() && bf.marker() == QTextBlockFormat::MarkerType::Checked) {
                // strike through the task's own line only, not lines continuing the item
                const int br = b.text().indexOf(kLineBreak);
                QTextCursor sc(doc);
                sc.setPosition(start);
                sc.setPosition(start + (br >= 0 ? br : len), QTextCursor::KeepAnchor);
                QTextCharFormat cf = colored(muted);
                cf.setFontStrikeOut(true);
                sc.mergeCharFormat(cf);
            }
            if (!b.textList())
                bf.setBottomMargin(10);
        }
        cur.setPosition(start);
        cur.setBlockFormat(bf);
        prevCode = code;
        Q_UNUSED(nextCode);
    }

    // inline: links, inline code, images
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const bool code = isCodeBlock(b);
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment f = it.fragment();
            if (!f.isValid())
                continue;
            const QTextCharFormat cf = f.charFormat();
            if (cf.isImageFormat()) {
                QTextImageFormat img = cf.toImageFormat();
                const QUrl url(img.name());
                const QString file = url.isLocalFile() ? url.toLocalFile() : img.name();
                QSize sz = QImageReader(file).size();
                if (sz.isValid()) {
                    qreal maxW = qMax<qreal>(100, m_width);
                    // in a table, each column gets an equal share of the width
                    // (minus cell padding and borders); several images in one
                    // cell share that cell
                    if (auto *t = qobject_cast<QTextTable *>(doc->frameAt(f.position()))) {
                        const int cols = qMax(1, t->columns());
                        qreal cellW = (m_width - 2) / cols - 2 * 8 - 1;
                        int imagesInCell = 0;
                        const QTextTableCell cell = t->cellAt(f.position());
                        for (QTextBlock cb = doc->findBlock(cell.firstPosition());
                             cb.isValid() && cb.position() <= cell.lastPosition(); cb = cb.next())
                            for (auto ci = cb.begin(); !ci.atEnd(); ++ci)
                                if (ci.fragment().charFormat().isImageFormat())
                                    imagesInCell += ci.fragment().length();
                        if (imagesInCell > 1)
                            cellW = cellW / imagesInCell - 4;
                        maxW = qMax<qreal>(24, cellW);
                    }
                    if (sz.width() > maxW)
                        sz = QSize(int(maxW), int(sz.height() * maxW / sz.width()));
                    img.setWidth(sz.width());
                    img.setHeight(sz.height());
                    QTextCursor ic(doc);
                    ic.setPosition(f.position());
                    ic.setPosition(f.position() + f.length(), QTextCursor::KeepAnchor);
                    ic.setCharFormat(img);
                }
                continue;
            }
            if (cf.isAnchor()) {
                const QString href = cf.anchorHref();
                QTextCharFormat lf;
                if (href.startsWith(QLatin1String("wiki:"))) {
                    QString target = QUrl::fromPercentEncoding(href.mid(5).toUtf8());
                    target = target.section(QLatin1Char('#'), 0, 0);
                    const bool resolved = target.isEmpty()
                        || (s_store && !s_store->resolveWikiLink(target, m_notePath).isEmpty());
                    lf.setForeground(resolved ? purple : alpha(purple, 140));
                    lf.setFontUnderline(true);
                    lf.setUnderlineColor(resolved ? alpha(purple, 90) : alpha(purple, 50));
                    lf.setUnderlineStyle(resolved ? QTextCharFormat::SingleUnderline
                                                  : QTextCharFormat::DashUnderline);
                } else {
                    lf.setForeground(blue);
                    lf.setFontUnderline(true);
                    lf.setUnderlineColor(alpha(blue, 110));
                }
                spans.append({f.position(), f.length(), lf});
            } else if (!code && cf.fontFixedPitch()) {
                QTextCharFormat icf = colored(cyan);
                icf.setBackground(surface);
                icf.setFontFamilies(monoFamilies);
                icf.setProperty(QTextFormat::FontPixelSize, int(m_baseSize * 0.9 + 0.5));
                spans.append({f.position(), f.length(), icf});
            }
        }
    }

    for (const Span &s : std::as_const(spans)) {
        QTextCursor c(doc);
        c.setPosition(s.start);
        c.setPosition(s.start + s.length, QTextCursor::KeepAnchor);
        c.mergeCharFormat(s.fmt);
    }

    // tables
    std::function<void(QTextFrame *)> styleFrames = [&](QTextFrame *frame) {
        for (QTextFrame *child : frame->childFrames()) {
            if (auto *t = qobject_cast<QTextTable *>(child)) {
                QTextTableFormat tf = t->format();
                tf.setBorder(1);
                tf.setBorderBrush(outline);
                tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
                tf.setBorderCollapse(true);
                tf.setCellPadding(8);
                tf.setCellSpacing(0);
                tf.setTopMargin(8);
                tf.setBottomMargin(14);
                t->setFormat(tf);
                // an empty paragraph can end up at the start of a cell (e.g. the
                // separator after a quote right above the table); it makes the
                // row taller and pushes that cell's text down
                for (int r = 0; r < t->rows(); ++r)
                    for (int c = 0; c < t->columns(); ++c) {
                        const QTextTableCell cell = t->cellAt(r, c);
                        for (QTextBlock b = doc->findBlock(cell.firstPosition());
                             b.isValid() && b.length() <= 1 && b.position() + b.length() <= cell.lastPosition();
                             b = doc->findBlock(cell.firstPosition())) {
                            QTextCursor dc(b);
                            dc.deleteChar();
                        }
                    }
                for (int c = 0; c < t->columns(); ++c) {
                    QTextTableCell cell = t->cellAt(0, c);
                    QTextCursor cc = cell.firstCursorPosition();
                    cc.setPosition(cell.lastCursorPosition().position(), QTextCursor::KeepAnchor);
                    QTextCharFormat bold = colored(blue);
                    bold.setFontWeight(QFont::Bold);
                    cc.mergeCharFormat(bold);
                }
            }
            styleFrames(child);
        }
    };
    styleFrames(doc->rootFrame());

    // line breaks inside list items -> line separator within the same block
    for (QTextCursor c = doc->find(QString(kLineBreak)); !c.isNull(); c = doc->find(QString(kLineBreak), c)) {
        const int at = c.selectionStart();
        c.setPosition(at);
        c.setPosition(at + 1, QTextCursor::KeepAnchor);
        if (doc->characterAt(at + 1) == QLatin1Char(' '))
            c.setPosition(at + 2, QTextCursor::KeepAnchor);
        c.insertText(QString(QChar::LineSeparator));
    }

    applySentinels(doc, kMarkOpen, kMarkClose, Highlight);
    applySentinels(doc, kTagOpen, kTagClose, Tag);

    // Qt Quick doesn't paint block backgrounds, but it does paint frames:
    // wrap runs of code lines and quote lines in padded, tinted frames.
    struct Run { int start; int end; bool code; };
    QVector<Run> runs;
    auto isQuote = [](const QTextBlock &b) {
        const QTextBlockFormat bf = b.blockFormat();
        return bf.hasProperty(QTextFormat::BlockQuoteLevel) && bf.intProperty(QTextFormat::BlockQuoteLevel) > 0;
    };
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (b.textList() || b.blockFormat().headingLevel() > 0)
            continue;
        const bool code = isCodeBlock(b);
        if (!code && !isQuote(b))
            continue;
        if (QTextFrame *in = doc->frameAt(b.position()); in != doc->rootFrame() && !isEmbedFrame(in))
            continue; // inside a table
        const int end = b.position() + b.length() - 1;
        if (!runs.isEmpty() && runs.last().code == code && runs.last().end + 1 == b.position())
            runs.last().end = end;
        else
            runs.append({b.position(), end, code});
    }
    for (int i = runs.size() - 1; i >= 0; --i) {
        const Run &r = runs.at(i);
        QTextFrameFormat ff;
        // quotes: no box, just indented; the purple bar is drawn by the view (see quoteRanges)
        if (r.code)
            ff.setBackground(codeBg);
        else if (m_export)
            ff.setBackground(quoteBg); // no view to draw the bar, so tint the quote
        ff.setPadding(r.code ? 10 : (m_export ? 8 : 2));
        ff.setLeftMargin(r.code || m_export ? 0 : 18);
        ff.setRightMargin(0);
        ff.setTopMargin(r.code ? 8 : 6);
        ff.setBottomMargin(r.code ? 14 : 12);
        ff.setBorder(0);
        QTextCursor fc(doc);
        fc.setPosition(r.start);
        fc.setPosition(r.end, QTextCursor::KeepAnchor);
        QTextFrame *frame = fc.insertFrame(ff);
        frame->setProperty("muistioCode", r.code);
    }
    // the quote separators have done their job; their empty lines collapse below
    for (QTextCursor c = doc->find(QString(kQuoteSplit)); !c.isNull(); c = doc->find(QString(kQuoteSplit), c))
        c.removeSelectedText();

    // final pass: spacing inside frames/tables, collapse leftover empty paragraphs
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QTextFrame *frame = doc->frameAt(b.position());
        QTextBlockFormat bf = b.blockFormat();
        bool changed = true;
        if (qobject_cast<QTextTable *>(frame)) {
            bf.setTopMargin(0);
            bf.setBottomMargin(0);
            // image lines exactly as tall as the image, text lines a little airier
            const bool image = b.text().contains(QChar::ObjectReplacementCharacter);
            bf.setLineHeight(image ? 100 : 120, QTextBlockFormat::ProportionalHeight);
        } else if (frame != doc->rootFrame() && !isEmbedFrame(frame)) {
            const bool code = frame->property("muistioCode").toBool();
            bf.setTopMargin(0);
            bf.setBottomMargin(0);
            bf.setLineHeight(code ? 135 : 140, QTextBlockFormat::ProportionalHeight);
        } else if (b.text().contains(QChar::ObjectReplacementCharacter)) {
            bf.setLineHeight(100, QTextBlockFormat::ProportionalHeight); // images
            bf.setTopMargin(10);
            bf.setBottomMargin(14);
        } else if (b.length() <= 1 && !b.textList()) {
            bf.setTopMargin(0);
            bf.setBottomMargin(0);
            bf.setLineHeight(1, QTextBlockFormat::FixedHeight);
        } else {
            changed = false;
        }
        if (changed) {
            QTextCursor c(b);
            c.setBlockFormat(bf);
        }
    }

    // custom checkboxes: take task items out of Qt's list markers and put a
    // drawn checkbox image at the start of the line instead
    QVector<QTextBlock> tasks;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        if (b.textList() && b.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker)
            tasks << b;
    for (int i = tasks.size() - 1; i >= 0; --i) {
        QTextBlock b = tasks.at(i);
        const bool checked = b.blockFormat().marker() == QTextBlockFormat::MarkerType::Checked;
        int indent = b.blockFormat().indent();
        if (QTextList *list = b.textList()) {
            indent = list->format().indent();
            list->remove(b);
        }
        QTextBlockFormat bf = b.blockFormat(); // re-read: no longer carries the list
        bf.setObjectIndex(-1);
        bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
        bf.setIndent(indent);
        bf.setProperty(kTaskProperty, checked ? 1 : 0);
        // the source ordinal from preprocess; embedded notes' tasks have none
        // and can't be ticked from here
        const QString bt = b.text();
        const int oa = bt.indexOf(kTaskOpen), oz = bt.indexOf(kTaskClose);
        if (oa >= 0 && oz > oa) {
            bf.setProperty(kTaskOrdinal, bt.mid(oa + 1, oz - oa - 1).toInt());
            QTextCursor rc(doc);
            rc.setPosition(b.position() + oa);
            int end = b.position() + oz + 1;
            if (oz + 1 < bt.size() && bt.at(oz + 1) == QLatin1Char(' '))
                ++end;
            rc.setPosition(end, QTextCursor::KeepAnchor);
            rc.removeSelectedText();
        }
        QTextCursor c(b);
        c.setBlockFormat(bf);

        QTextImageFormat box;
        box.setName(checkboxUrl(checked));
        box.setWidth(18);
        box.setHeight(18);
        box.setVerticalAlignment(QTextCharFormat::AlignMiddle);
        c.setPosition(b.position());
        c.insertImage(box);
        QTextCharFormat gap = b.charFormat();
        gap.setFontStrikeOut(false);
        c.insertText(QStringLiteral("  "), gap);
    }

    // fold chevrons on headings
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (b.blockFormat().headingLevel() <= 0)
            continue;
        const QString t = b.text();
        const int a = t.indexOf(kHeadOpen);
        const int z = t.indexOf(kHeadClose);
        if (a < 0 || z < a)
            continue;
        const int ordinal = t.mid(a + 1, z - a - 1).toInt();
        const bool folded = m_folded.contains(m_headingKeys.value(ordinal));
        QTextCursor c(doc);
        c.setPosition(b.position() + a);
        c.setPosition(b.position() + z + 1, QTextCursor::KeepAnchor);
        if (z + 1 < t.size() && t.at(z + 1) == QLatin1Char(' '))
            c.setPosition(b.position() + z + 2, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        if (m_export)
            continue; // no fold arrows on paper
        QTextImageFormat chev;
        chev.setName(chevronUrl(folded));
        chev.setWidth(18);
        chev.setHeight(18);
        chev.setVerticalAlignment(QTextCharFormat::AlignMiddle);
        chev.setAnchor(true);
        chev.setAnchorHref(QStringLiteral("fold:%1").arg(ordinal));
        c.insertImage(chev);
        QTextCharFormat gap = c.charFormat();
        gap.setAnchor(false);
        gap.setAnchorHref(QString());
        c.insertText(QStringLiteral(" "), gap);
        QTextBlockFormat bf = b.blockFormat();
        bf.setProperty(kHeadingProperty, ordinal);
        QTextCursor bc(b);
        bc.setBlockFormat(bf);
    }

    // embed titles: quiet, but still a link to the note
    std::function<void(QTextFrame *)> titles = [&](QTextFrame *parent) {
        for (QTextFrame *f : parent->childFrames()) {
            if (!isEmbedFrame(f))
                continue;
            const QTextBlock tb = doc->findBlock(f->firstPosition());
            QTextCursor c(doc);
            c.setPosition(tb.position());
            c.setPosition(tb.position() + tb.length() - 1, QTextCursor::KeepAnchor);
            QTextCharFormat tf;
            tf.setForeground(fgDim);
            tf.setFontUnderline(false);
            c.mergeCharFormat(tf);
        }
    };
    titles(doc->rootFrame());

    cur.endEditBlock();

    // where the quotes ended up, for the view to draw their bars
    m_quoteRanges.clear();
    m_embedRanges.clear();
    std::function<void(QTextFrame *)> collect = [&](QTextFrame *parent) {
        for (QTextFrame *f : parent->childFrames()) {
            if (isEmbedFrame(f)) {
                m_embedRanges << QVariantMap{{"start", f->firstPosition()}, {"end", f->lastPosition()}};
                collect(f);
            } else if (!qobject_cast<QTextTable *>(f) && f->property("muistioCode").isValid()
                       && !f->property("muistioCode").toBool()) {
                m_quoteRanges << QVariantMap{{"start", f->firstPosition()}, {"end", f->lastPosition()}};
            }
        }
    };
    collect(doc->rootFrame());
}

QVariantList MarkdownRenderer::quoteRanges() const
{
    return m_quoteRanges;
}

void MarkdownRenderer::render()
{
    if (!m_quickDoc)
        return;
    QTextDocument *doc = m_quickDoc->textDocument();
    if (!doc)
        return;
    loadColors();
    doc->setMarkdown(preprocess(m_markdown), QTextDocument::MarkdownDialectGitHub);
    style(doc);
    emit rendered();
}

void MarkdownRenderer::renderExport(QTextDocument *doc, bool light)
{
    const bool wasExport = m_export;
    const QStringList folded = m_folded;
    m_export = true;
    m_folded.clear(); // everything shows in an export
    light ? loadLightColors() : loadColors();
    doc->setMarkdown(preprocess(m_markdown), QTextDocument::MarkdownDialectGitHub);
    style(doc);
    QTextFrameFormat root = doc->rootFrame()->frameFormat();
    root.setBackground(bgColor);
    doc->rootFrame()->setFrameFormat(root);
    m_folded = folded;
    m_export = wasExport;
    loadColors(); // back to the app's colours for the views
}

QColor MarkdownRenderer::exportBackground(bool light)
{
    if (light)
        return QColor("#ffffff");
    return ColorScheme::color("bg", "#1a1b26");
}

QColor MarkdownRenderer::exportText(bool light)
{
    if (light)
        return QColor("#343b58");
    return ColorScheme::color("text", "#c0caf5");
}

int MarkdownRenderer::taskIndexAt(int pos) const
{
    if (!m_quickDoc)
        return -1;
    QTextDocument *doc = m_quickDoc->textDocument();
    const QTextBlock target = doc->findBlock(pos);
    if (!target.isValid() || !target.blockFormat().hasProperty(kTaskOrdinal))
        return -1;
    return target.blockFormat().intProperty(kTaskOrdinal);
}

QVariantList MarkdownRenderer::headingPositions() const
{
    QVariantList out;
    if (!m_quickDoc)
        return out;
    // indexed by source heading ordinal; -1 for headings hidden by a fold
    for (int i = 0; i < m_headingKeys.size(); ++i)
        out << -1;
    QTextDocument *doc = m_quickDoc->textDocument();
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        if (b.blockFormat().hasProperty(kHeadingProperty)) {
            const int o = b.blockFormat().intProperty(kHeadingProperty);
            if (o >= 0 && o < out.size())
                out[o] = b.position();
        }
    return out;
}

int MarkdownRenderer::taskPosition(int ordinal) const
{
    if (!m_quickDoc)
        return -1;
    QTextDocument *doc = m_quickDoc->textDocument();
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        if (b.blockFormat().hasProperty(kTaskOrdinal) && b.blockFormat().intProperty(kTaskOrdinal) == ordinal)
            return b.position();
    return -1;
}

int MarkdownRenderer::blockEnd(int pos) const
{
    if (!m_quickDoc)
        return -1;
    const QTextBlock b = m_quickDoc->textDocument()->findBlock(pos);
    return b.isValid() ? b.position() + b.length() - 1 : -1;
}

int MarkdownRenderer::blockStart(int pos) const
{
    if (!m_quickDoc)
        return -1;
    const QTextBlock b = m_quickDoc->textDocument()->findBlock(pos);
    return b.isValid() ? b.position() : -1;
}
