#include "markdownrenderer.h"
#include "notestore.h"
#include "colorscheme.h"

#include <QDir>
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

QString MarkdownRenderer::transformInline(const QString &segment) const
{
    static const QRegularExpression embedRe(QStringLiteral("!\\[\\[([^\\]|\\n]+?)(?:\\|([^\\]\\n]*))?\\]\\]"));
    static const QRegularExpression wikiRe(
        QStringLiteral("\\[\\[([^\\[\\]|#\\n]*)(#[^\\[\\]|\\n]*)?(?:\\|([^\\]\\n]+))?\\]\\]"));
    static const QRegularExpression imageRe(QStringLiteral("!\\[([^\\]\\n]*)\\]\\(([^)\\s]+)(\\s+\"[^\"]*\")?\\)"));
    static const QRegularExpression markRe(QStringLiteral("==(?=\\S)(.+?)(?<=\\S)=="));
    static const QRegularExpression tagRe(QStringLiteral("(?<![\\w#&/(\\]])#([\\p{L}_][\\p{L}\\p{N}_/-]*)"));

    QString s = segment;

    // ![[image.png]] / ![[Note]]
    s = replaceAll(s, embedRe, [this](const QRegularExpressionMatch &m) {
        const QString name = m.captured(1).trimmed();
        if (isImageName(name)) {
            const QString path = s_store ? s_store->findFile(name, m_notePath) : QString();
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
    s = replaceAll(s, imageRe, [this](const QRegularExpressionMatch &m) {
        const QString dest = m.captured(2);
        if (QUrl(dest).scheme().size() > 1 || !s_store)
            return m.captured(0);
        const QString path = s_store->resolveRelative(dest, m_notePath);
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
        QStringList kept = lines.mid(0, start);
        bool inFence = false;
        int foldLevel = 0; // >0 while skipping content under a folded heading
        for (int i = start; i < lines.size(); ++i) {
            const QString &line = lines[i];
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
    QChar fenceChar;
    for (int li = 0; li < lines.size(); ++li) {
        const QString &line = lines[li];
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
        // transform only outside inline code spans
        QString result;
        // Obsidian-style: a single newline is a line break (trailing "  ").
        // Inside a list item Qt's importer would turn that into a new list entry
        // (with its own bullet/checkbox), so use an inline <br> there instead.
        if (listItemRe.match(line).hasMatch())
            inList = true;
        else if (line.trimmed().isEmpty())
            inList = false;
        const bool hardBreak = !m_strict && !line.trimmed().isEmpty() && !line.endsWith(QLatin1String("  "))
                               && !line.endsWith(QLatin1Char('\\'));
        const QString next = li + 1 < lines.size() ? lines[li + 1] : QString();
        const bool breakInList = inList && !next.trimmed().isEmpty() && !listItemRe.match(next).hasMatch()
                                 && !next.trimmed().startsWith(QLatin1Char('#'));
        int last = 0;
        for (auto it = codeSpanRe.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            result += transformInline(line.mid(last, m.capturedStart() - last));
            result += m.captured(0);
            last = m.capturedEnd();
        }
        result += transformInline(line.mid(last));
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
            if (bf.marker() == QTextBlockFormat::MarkerType::Checked) {
                QTextCharFormat cf = colored(muted);
                cf.setFontStrikeOut(true);
                bc.mergeCharFormat(cf);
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
                    const qreal maxW = qMax<qreal>(100, m_width);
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
        if (b.document()->frameAt(b.position()) != doc->rootFrame())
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
        ff.setBackground(r.code ? codeBg : quoteBg);
        ff.setPadding(r.code ? 10 : 8);
        ff.setLeftMargin(0);
        ff.setRightMargin(0);
        ff.setTopMargin(r.code ? 8 : 4);
        ff.setBottomMargin(r.code ? 14 : 12);
        ff.setBorder(0);
        QTextCursor fc(doc);
        fc.setPosition(r.start);
        fc.setPosition(r.end, QTextCursor::KeepAnchor);
        QTextFrame *frame = fc.insertFrame(ff);
        frame->setProperty("muistioCode", r.code);
    }

    // final pass: spacing inside frames/tables, collapse leftover empty paragraphs
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QTextFrame *frame = doc->frameAt(b.position());
        QTextBlockFormat bf = b.blockFormat();
        bool changed = true;
        if (qobject_cast<QTextTable *>(frame)) {
            bf.setTopMargin(0);
            bf.setBottomMargin(0);
            bf.setLineHeight(120, QTextBlockFormat::ProportionalHeight);
        } else if (frame != doc->rootFrame()) {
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
        if (b.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker)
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

    cur.endEditBlock();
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

int MarkdownRenderer::taskIndexAt(int pos) const
{
    if (!m_quickDoc)
        return -1;
    QTextDocument *doc = m_quickDoc->textDocument();
    const QTextBlock target = doc->findBlock(pos);
    if (!target.isValid() || !target.blockFormat().hasProperty(kTaskProperty))
        return -1;
    int n = 0;
    for (QTextBlock b = doc->begin(); b.isValid() && b != target; b = b.next())
        if (b.blockFormat().hasProperty(kTaskProperty))
            ++n;
    return n;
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

int MarkdownRenderer::blockStart(int pos) const
{
    if (!m_quickDoc)
        return -1;
    const QTextBlock b = m_quickDoc->textDocument()->findBlock(pos);
    return b.isValid() ? b.position() : -1;
}
