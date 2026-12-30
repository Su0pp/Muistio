#pragma once

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include <QTimer>

class NoteStore;
class QTextDocument;

// Renders Markdown into a QML TextEdit's document (reading view).
class MarkdownRenderer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument WRITE setTextDocument NOTIFY textDocumentChanged)
    Q_PROPERTY(QString markdown READ markdown WRITE setMarkdown NOTIFY markdownChanged)
    Q_PROPERTY(QString notePath READ notePath WRITE setNotePath NOTIFY notePathChanged)
    Q_PROPERTY(int baseFontSize READ baseFontSize WRITE setBaseFontSize NOTIFY baseFontSizeChanged)
    Q_PROPERTY(qreal contentWidth READ contentWidth WRITE setContentWidth NOTIFY contentWidthChanged)
    Q_PROPERTY(QStringList folded READ folded WRITE setFolded NOTIFY foldedChanged)
    // leaves out finished tasks
    Q_PROPERTY(bool hideDone READ hideDone WRITE setHideDone NOTIFY hideDoneChanged)
    // off in the link preview, where nothing folds
    Q_PROPERTY(bool foldArrows MEMBER m_foldArrows)
    Q_PROPERTY(bool strictLineBreaks READ strictLineBreaks WRITE setStrictLineBreaks NOTIFY strictLineBreaksChanged)

public:
    explicit MarkdownRenderer(QObject *parent = nullptr);

    static void setStore(NoteStore *store) { s_store = store; }

    QQuickTextDocument *textDocument() const { return m_quickDoc; }
    void setTextDocument(QQuickTextDocument *doc);
    QString markdown() const { return m_markdown; }
    void setMarkdown(const QString &md);
    QString notePath() const { return m_notePath; }
    void setNotePath(const QString &p);
    int baseFontSize() const { return m_baseSize; }
    void setBaseFontSize(int px);
    qreal contentWidth() const { return m_width; }
    void setContentWidth(qreal w);
    QStringList folded() const { return m_folded; }
    void setFolded(const QStringList &keys);
    bool hideDone() const { return m_hideDone; }
    void setHideDone(bool on);
    bool strictLineBreaks() const { return m_strict; }
    void setStrictLineBreaks(bool on) { if (on == m_strict) return; m_strict = on; m_timer.start(0); emit strictLineBreaksChanged(); }

    // fold key ("level|text") of the nth heading in the source, and all of them
    Q_INVOKABLE QString foldKey(int ordinal) const { return m_headingKeys.value(ordinal); }
    Q_INVOKABLE QStringList allFoldKeys() const { return m_headingKeys; }

    // index of the task (checkbox list item) at a document position, or -1
    Q_INVOKABLE int taskIndexAt(int pos) const;
    Q_INVOKABLE int blockStart(int pos) const;
    Q_INVOKABLE QVariantList headingPositions() const;
    // [{start, end}] document positions of each quote, for drawing the side bar
    Q_INVOKABLE QVariantList quoteRanges() const;
    // callouts: [{start, end, color, icon, key, collapsed}]; key is empty if it doesn't fold
    Q_INVOKABLE QVariantList calloutRanges() const { return m_calloutRanges; }
    Q_INVOKABLE QVariantList embedRanges() const { return m_embedRanges; }
    Q_INVOKABLE void refresh() { render(); }
    // where the task with this source ordinal is shown, or -1 (folded away)
    Q_INVOKABLE int taskPosition(int ordinal) const;
    // the end of the line `pos` is on
    Q_INVOKABLE int blockEnd(int pos) const;

    // For export: renders `markdown` into a standalone document with nothing
    // folded, no fold arrows, and backgrounds on quotes and embeds (which the
    // views draw as overlays). `light` uses colours meant for printing.
    void renderExport(QTextDocument *doc, bool light);
    static QColor exportBackground(bool light);
    static QColor exportText(bool light);

signals:
    void textDocumentChanged();
    void markdownChanged();
    void notePathChanged();
    void baseFontSizeChanged();
    void contentWidthChanged();
    void foldedChanged();
    void hideDoneChanged();
    void strictLineBreaksChanged();
    void rendered();

private:
    void render();
    QString preprocess(const QString &md);
    QString transformInline(const QString &segment, const QString &fromPath) const;
    QStringList expandEmbeds(const QStringList &lines) const;
    void style(QTextDocument *doc) const;
    void applySentinels(QTextDocument *doc, QChar open, QChar close, int kind) const;

    static NoteStore *s_store;
    QPointer<QQuickTextDocument> m_quickDoc;
    QString m_markdown;
    QString m_notePath;
    int m_baseSize = 16;
    qreal m_width = 600;
    bool m_export = false;
    QTimer m_timer;
    QStringList m_folded;
    bool m_strict = false;
    bool m_foldArrows = true;
    bool m_hideDone = false;
    mutable QVariantList m_quoteRanges;
    mutable QVariantList m_calloutRanges;
    QVariantList m_callouts; // the ones in the text being rendered, by number
    QStringList expandCallouts(const QStringList &lines);
    QStringList markDueDates(QStringList lines) const;
    mutable QVariantList m_embedRanges;
    QStringList m_headingKeys;
};
