#include "markdownrenderer.h"
#include "notestore.h"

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
const QColor fg("#c0caf5");
const QColor fgDim("#a9b1d6");
const QColor muted("#565f89");
const QColor blue("#7aa2f7");
const QColor cyan("#7dcfff");
const QColor purple("#bb9af7");
const QColor green("#9ece6a");
const QColor orange("#ff9e64");
const QColor yellow("#e0af68");
const QColor surface("#24283b");
const QColor codeBg("#16161e");
const QColor quoteBg(187, 154, 247, 22);
const QColor outline("#3b4261");

const QStringList monoFamilies{QStringLiteral("JetBrains Mono"), QStringLiteral("Fira Code"),
                               QStringLiteral("Source Code Pro"), QStringLiteral("Hack"),
                               QStringLiteral("DejaVu Sans Mono"), QStringLiteral("monospace")};

// Private-use characters mark spans the Markdown importer doesn't know about.
const QChar kMarkOpen(0xE000), kMarkClose(0xE001), kTagOpen(0xE002), kTagClose(0xE003);

enum SentinelKind { Highlight, Tag };

const int kTaskProperty = QTextFormat::UserProperty + 1; // 0 = open, 1 = done

// M3-style checkbox images (drawn at 3x for HiDPI), cached on disk for the TextEdit
QString checkboxUrl(bool checked)
{
    static QString urls[2];
    QString &url = urls[checked ? 1 : 0];
    if (!url.isEmpty())
        return url;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    const QString path = dir + (checked ? QStringLiteral("/checkbox-on-v1.png") : QStringLiteral("/checkbox-off-v1.png"));
    if (!QFileInfo::exists(path)) {
        const int s = 54; // 18px * 3
        QImage img(s, s, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF box(4.5, 4.5, s - 9, s - 9);
        if (checked) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#7aa2f7"));
            p.drawRoundedRect(box, 13, 13);
            QPen pen(QColor("#1a1b26"), 6.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            QPainterPath tick;
            tick.moveTo(15, 28);
            tick.lineTo(23.5, 36.5);
            tick.lineTo(39.5, 18.5);
            p.drawPath(tick);
        } else {
            p.setPen(QPen(QColor("#737aa2"), 5));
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

QString MarkdownRenderer::preprocess(const QString &md) const
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```+|~~~+)"));
    static const QRegularExpression codeSpanRe(QStringLiteral("(`+)(.+?)\\1"));

    QStringList lines = md.split(QLatin1Char('\n'));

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

    QStringList out;
    out.reserve(lines.size());
    bool inFence = false;
    QChar fenceChar;
    for (const QString &line : std::as_const(lines)) {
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
        // Obsidian-style: a single newline is a line break (trailing "  ")
        const bool hardBreak = !line.trimmed().isEmpty() && !line.endsWith(QLatin1String("  "))
                               && !line.endsWith(QLatin1Char('\\'));
        int last = 0;
        for (auto it = codeSpanRe.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            result += transformInline(line.mid(last, m.capturedStart() - last));
            result += m.captured(0);
            last = m.capturedEnd();
        }
        result += transformInline(line.mid(last));
        if (hardBreak)
            result += QStringLiteral("  ");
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
        fmt.setBackground(QColor(224, 175, 104, 50));
    } else {
        fmt.setForeground(cyan);
        fmt.setBackground(QColor(125, 207, 255, 30));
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
                    lf.setForeground(resolved ? purple : QColor(187, 154, 247, 140));
                    lf.setFontUnderline(true);
                    lf.setUnderlineColor(resolved ? QColor(187, 154, 247, 90) : QColor(187, 154, 247, 50));
                    lf.setUnderlineStyle(resolved ? QTextCharFormat::SingleUnderline
                                                  : QTextCharFormat::DashUnderline);
                } else {
                    lf.setForeground(blue);
                    lf.setFontUnderline(true);
                    lf.setUnderlineColor(QColor(122, 162, 247, 110));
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

    cur.endEditBlock();
}

void MarkdownRenderer::render()
{
    if (!m_quickDoc)
        return;
    QTextDocument *doc = m_quickDoc->textDocument();
    if (!doc)
        return;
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
    QTextDocument *doc = m_quickDoc->textDocument();
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        if (b.blockFormat().headingLevel() > 0)
            out << b.position();
    return out;
}

int MarkdownRenderer::blockStart(int pos) const
{
    if (!m_quickDoc)
        return -1;
    const QTextBlock b = m_quickDoc->textDocument()->findBlock(pos);
    return b.isValid() ? b.position() : -1;
}
