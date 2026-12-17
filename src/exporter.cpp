#include "exporter.h"

#include "colorscheme.h"
#include "markdownrenderer.h"
#include "notestore.h"

#include <QAbstractTextDocumentLayout>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTextDocument>
#include <QTextFrame>
#include <QUrl>

namespace {

// Drops front matter (it's metadata, not content) and, if asked, puts
// "# Title" at the top unless the note already starts with it.
QString prepare(const QString &text, const QString &title, bool includeTitle)
{
    QStringList lines = text.split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.first().trimmed() == QLatin1String("---")) {
        for (int i = 1; i < lines.size(); ++i)
            if (lines[i].trimmed() == QLatin1String("---") || lines[i].trimmed() == QLatin1String("...")) {
                lines = lines.mid(i + 1);
                break;
            }
    }
    const int start = 0;
    if (!includeTitle)
        return lines.join(QLatin1Char('\n'));
    for (int i = start; i < lines.size(); ++i) {
        const QString t = lines[i].trimmed();
        if (t.isEmpty())
            continue;
        if (t.startsWith(QLatin1String("# ")) && t.mid(2).trimmed().compare(title, Qt::CaseInsensitive) == 0)
            return lines.join(QLatin1Char('\n')); // already there
        break;
    }
    lines.insert(start, QStringLiteral("# ") + title);
    lines.insert(start + 1, QString());
    return lines.join(QLatin1Char('\n'));
}

QString cssColor(const QColor &c) { return c.name(QColor::HexRgb); }

} // namespace

Exporter::Exporter(NoteStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
}

QString Exporter::urlToPath(const QUrl &url) const
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

QString Exporter::suggestedPath(const QString &notePath, const QString &format) const
{
    QSettings settings(QStringLiteral("Muistio"), QStringLiteral("Muistio"));
    QString dir = settings.value(QStringLiteral("exportFolder")).toString();
    if (dir.isEmpty() || !QFileInfo(dir).isDir())
        dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    return dir + QLatin1Char('/') + QFileInfo(notePath).completeBaseName() + QLatin1Char('.') + format;
}

QString Exporter::exportNote(const QString &notePath, const QString &outFile, const QVariantMap &options)
{
    const QString format = options.value(QStringLiteral("format"), QStringLiteral("pdf")).toString();
    const bool light = options.value(QStringLiteral("light"), false).toBool();
    const bool includeTitle = options.value(QStringLiteral("includeTitle"), true).toBool();
    const int fontSize = options.value(QStringLiteral("fontSize"), 16).toInt();
    if (outFile.isEmpty())
        return tr("No file chosen");

    QFile in(notePath);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
        return tr("Couldn't read the note");
    const QString title = QFileInfo(notePath).completeBaseName();
    const QString markdown = prepare(QString::fromUtf8(in.readAll()), title, includeTitle);

    // page geometry, at 96 dpi so the reading view's pixel sizes carry over
    const bool letter = options.value(QStringLiteral("pageSize")).toString() == QLatin1String("letter");
    const QPageSize pageSize(letter ? QPageSize::Letter : QPageSize::A4);
    const QSize pagePx = pageSize.sizePixels(96);
    const qreal margin = 64;
    const qreal width = format == QLatin1String("pdf") ? pagePx.width() - 2 * margin : 760;

    QTextDocument doc;
    QFont base = doc.defaultFont();
    base.setPixelSize(fontSize);
    doc.setDefaultFont(base);
    MarkdownRenderer renderer;
    renderer.setNotePath(notePath);
    renderer.setBaseFontSize(fontSize);
    renderer.setContentWidth(width);
    renderer.setMarkdown(markdown);
    renderer.renderExport(&doc, light);

    const QColor bg = MarkdownRenderer::exportBackground(light);
    const QColor fg = MarkdownRenderer::exportText(light);

    QSettings settings(QStringLiteral("Muistio"), QStringLiteral("Muistio"));
    settings.setValue(QStringLiteral("exportFolder"), QFileInfo(outFile).absolutePath());

    if (format == QLatin1String("html")) {
        doc.setTextWidth(width);
        QString html = doc.toHtml();
        // pictures go inside the file, so it works on its own
        static const QRegularExpression imgRe(QStringLiteral("<img src=\"([^\"]+)\""));
        QMimeDatabase mimes;
        QString out;
        int last = 0;
        for (auto it = imgRe.globalMatch(html); it.hasNext();) {
            const auto m = it.next();
            const QUrl url(QString(m.captured(1)).replace(QStringLiteral("&amp;"), QStringLiteral("&")));
            const QString file = url.isLocalFile() ? url.toLocalFile() : url.toString();
            QFile f(file);
            if (!QFileInfo(file).isAbsolute() || !f.open(QIODevice::ReadOnly))
                continue;
            out += html.mid(last, m.capturedStart(1) - last);
            out += QStringLiteral("data:") + mimes.mimeTypeForFile(file).name() + QStringLiteral(";base64,")
                   + QString::fromLatin1(f.readAll().toBase64());
            last = m.capturedEnd(1);
        }
        out += html.mid(last);
        html = out;

        const QString css = QStringLiteral(
            "<title>%1</title>\n<style type=\"text/css\">\n"
            "html { background: %2; }\n"
            "body { background: %2; color: %3; max-width: %4px; margin: 48px auto !important; padding: 0 24px; }\n"
            "a { color: %5; }\n"
            "img { max-width: 100%; height: auto; }\n"
            "</style>\n")
            .arg(title.toHtmlEscaped(), cssColor(bg), cssColor(fg), QString::number(int(width)),
                 cssColor(light ? QColor("#2e5cb8") : ColorScheme::color("blue", "#7aa2f7")));
        html.replace(QStringLiteral("</head>"), css + QStringLiteral("</head>"));

        QSaveFile f(outFile);
        if (!f.open(QIODevice::WriteOnly))
            return tr("Couldn't write “%1”").arg(QFileInfo(outFile).fileName());
        f.write(html.toUtf8());
        if (!f.commit())
            return tr("Couldn't write “%1”").arg(QFileInfo(outFile).fileName());
        return {};
    }

    // PDF: lay the document out in pages and paint each one, background included
    QPdfWriter pdf(outFile);
    pdf.setResolution(96);
    pdf.setPageSize(pageSize);
    pdf.setPageMargins(QMarginsF(0, 0, 0, 0));
    pdf.setTitle(title);
    pdf.setCreator(QStringLiteral("Muistio"));

    doc.setDocumentMargin(margin);
    doc.setPageSize(QSizeF(pagePx));
    const int pages = doc.pageCount();
    QPainter p;
    if (!p.begin(&pdf))
        return tr("Couldn't write “%1”").arg(QFileInfo(outFile).fileName());
    QFont footer = base;
    footer.setPixelSize(11);
    for (int i = 0; i < pages; ++i) {
        if (i > 0)
            pdf.newPage();
        p.fillRect(QRect(QPoint(0, 0), pagePx), bg);
        p.save();
        p.translate(0, -i * pagePx.height());
        const QRectF clip(0, i * pagePx.height(), pagePx.width(), pagePx.height());
        QAbstractTextDocumentLayout::PaintContext ctx;
        ctx.clip = clip;
        ctx.palette.setColor(QPalette::Text, fg);
        p.setClipRect(clip);
        doc.documentLayout()->draw(&p, ctx);
        p.restore();
        if (pages > 1) {
            p.setFont(footer);
            QColor c = fg;
            c.setAlpha(110);
            p.setPen(c);
            p.drawText(QRectF(0, pagePx.height() - margin * 0.75, pagePx.width(), margin * 0.5), Qt::AlignCenter,
                       QStringLiteral("%1 / %2").arg(i + 1).arg(pages));
        }
    }
    p.end();
    return {};
}
