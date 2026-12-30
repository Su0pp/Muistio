#pragma once

#include <QPointer>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QSet>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTimer>

// Source-mode Markdown highlighting for a QML TextArea/TextEdit.
class MarkdownHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument WRITE setTextDocument NOTIFY textDocumentChanged)
    Q_PROPERTY(int baseFontSize READ baseFontSize WRITE setBaseFontSize NOTIFY baseFontSizeChanged)
    Q_PROPERTY(bool livePreview READ livePreview WRITE setLivePreview NOTIFY livePreviewChanged)
    Q_PROPERTY(QString notePath READ notePath WRITE setNotePath NOTIFY notePathChanged)
    Q_PROPERTY(qreal contentWidth READ contentWidth WRITE setContentWidth NOTIFY contentWidthChanged)
    // finished tasks are hidden, except the line with the caret
    Q_PROPERTY(bool hideDone READ hideDone WRITE setHideDone NOTIFY hideDoneChanged)
    Q_PROPERTY(QStringList folded READ folded WRITE setFolded NOTIFY foldedChanged)

public:
    explicit MarkdownHighlighter(QObject *parent = nullptr);

    QQuickTextDocument *textDocument() const { return m_quickDoc; }
    void setTextDocument(QQuickTextDocument *doc);

    int baseFontSize() const { return m_baseSize; }
    void setBaseFontSize(int px);

    static void setStore(class NoteStore *store) { s_store = store; }

    bool livePreview() const { return m_live; }
    void setLivePreview(bool on);
    QString notePath() const { return m_notePath; }
    void setNotePath(const QString &p);
    qreal contentWidth() const { return m_contentWidth; }
    void setContentWidth(qreal w);
    QStringList folded() const { return m_folded; }
    bool hideDone() const { return m_hideDone; }
    void setHideDone(bool on);
    // the day has changed: what the dates say has too
    Q_INVOKABLE void refreshDates();
    // for a caret that landed on a hidden task: the nearest line that shows, going
    // forwards or backwards; -1 if the position isn't on one
    Q_INVOKABLE int skipDone(int pos, bool forwards) const;
    Q_INVOKABLE bool isDoneHidden(int pos) const;
    void setFolded(const QStringList &keys);

    // Live preview: lines touched by [start, end] show their raw Markdown
    Q_INVOKABLE void setActiveRange(int startPos, int endPos);
    Q_INVOKABLE int blockAt(int pos) const;
    // Things to draw over hidden markup: [{id, type, pos, block, ...}]. Only the lines
    // between two positions; embedded notes always, as their height is needed.
    Q_INVOKABLE QVariantList decorations(int from, int to) const;
    // the end of the line at a position, and a line's text up to a position
    Q_INVOKABLE int lineEnd(int pos) const;
    Q_INVOKABLE QString lineBefore(int pos) const;
    // Folding: re-apply after edits; key of the fold hiding pos ("" if visible)
    Q_INVOKABLE void applyFolds();
    // live preview: the view reports how tall an embedded note's card is
    Q_INVOKABLE void setEmbedHeight(const QString &target, int height);
    // replaces [{start, length, replacement}] in the editor's text as one undo step;
    // returns the position just after the last replacement
    Q_INVOKABLE int replaceRanges(const QVariantList &ranges, int caret = -1);
    Q_INVOKABLE QString foldHiding(int pos) const;
    // spell checking: the caret's position (the word being typed isn't marked
    // until you finish it), and the misspelled word at a position
    // ({start, length, word}, or empty)
    Q_INVOKABLE void setCaret(int pos);
    Q_INVOKABLE QVariantMap misspelledAt(int pos) const;
    Q_INVOKABLE void replaceWord(int start, int length, const QString &with);
    // the misspelled words between two positions: [{id, pos, length}] (the view draws the squiggles;
    // Qt Quick can't draw coloured wavy underlines itself)
    Q_INVOKABLE QVariantList misspellings(int from, int to) const;

signals:
    void spellingChanged();
    void textDocumentChanged();
    void baseFontSizeChanged();
    void livePreviewChanged();
    void notePathChanged();
    void contentWidthChanged();
    void foldedChanged();
    void hideDoneChanged();
    void layoutChanged();

protected:
    void highlightBlock(const QString &text) override;

private:
    void collapseEmptyHidden();
    enum State { Normal = 0, InFence = 1, InFrontMatter = 2, InCallout = 3, InCalloutFence = 4 };
    bool m_hasEmbeds = false, m_hasCallouts = false; // seen in this note, so worth looking for
    bool m_bareCallout = false; // a callout's first line without a title: the view writes one

    struct Hide { int start; int length; qreal gap; };
    void markDue(const QString &text, int from, bool done);
    void addHide(int start, int length, qreal gap = 0) { m_hides.append({start, length, gap}); }
    void highlightImpl(const QString &text);
    void applyLive(const QString &text);
    bool isActiveBlock(int blockNumber) const;
    QSize imageSize(const QString &spec) const;
    QString resolveImage(const QString &spec) const;

    void buildFormats();
    void apply(int start, int length, const QTextCharFormat &fmt);
    void highlightInline(const QString &text, int from);
    bool isFree(const QVector<bool> &mask, int start, int length) const;
    void mark(QVector<bool> &mask, int start, int length) const;

    static class NoteStore *s_store;
    QPointer<QQuickTextDocument> m_quickDoc;
    bool m_live = false;
    int m_activeFirst = -1;
    int m_activeLast = -1;
    QString m_notePath;
    qreal m_contentWidth = 600;
    QStringList m_folded;
    bool m_hideDone = false;
    QHash<int, QString> m_calloutHidden; // lines of collapsed callouts, with the key that opens them
    QSet<int> m_doneHidden; // of the hidden lines, the finished tasks
    QVector<Hide> m_hides;
    bool m_hrLine = false;
    QString m_imageSpec;
    QString m_embedTarget;
    int m_caret = -1;
    int m_skippedBlock = -1; // block whose word at the caret went unmarked
    QTimer m_spellSignal;
    bool m_typing = false;      // the text changed since the caret last moved
    int m_caretRevision = -1;
    struct Word { int start; int length; };
    QVector<Word> misspelled(const QString &text, int caretInBlock, bool *skippedAtCaret = nullptr) const;
    bool hasProse(int blockNumber, int state, int previousState) const;
    void checkSpelling();
    void markMisspelled(QTextBlock b, const QString &text);              // ![[Note]] line in the block being highlighted
    QHash<QString, int> m_embedHeights;
    bool isNoteEmbed(const QString &wiki) const;
    mutable QHash<QString, QSize> m_imageSizes;
    QSet<int> m_hiddenBlocks;
    QTimer m_colorTimer; // lines inside folded sections (live preview)
    int m_baseSize = 16;

    QTextCharFormat m_heading[7];
    QTextCharFormat m_marker, m_bold, m_italic, m_strike, m_highlight, m_code, m_codeBlock,
        m_fence, m_link, m_url, m_wiki, m_tag, m_quote, m_quoteMarker, m_listMarker, m_taskOpen,
        m_taskDone, m_doneText, m_rule;
};
