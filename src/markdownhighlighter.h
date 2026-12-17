#pragma once

#include <QPointer>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

// Source-mode Markdown highlighting for a QML TextArea/TextEdit.
class MarkdownHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
    Q_PROPERTY(QQuickTextDocument *textDocument READ textDocument WRITE setTextDocument NOTIFY textDocumentChanged)
    Q_PROPERTY(int baseFontSize READ baseFontSize WRITE setBaseFontSize NOTIFY baseFontSizeChanged)

public:
    explicit MarkdownHighlighter(QObject *parent = nullptr);

    QQuickTextDocument *textDocument() const { return m_quickDoc; }
    void setTextDocument(QQuickTextDocument *doc);

    int baseFontSize() const { return m_baseSize; }
    void setBaseFontSize(int px);

signals:
    void textDocumentChanged();
    void baseFontSizeChanged();

protected:
    void highlightBlock(const QString &text) override;

private:
    enum State { Normal = 0, InFence = 1 };

    void buildFormats();
    void apply(int start, int length, const QTextCharFormat &fmt);
    void highlightInline(const QString &text, int from);
    bool isFree(const QVector<bool> &mask, int start, int length) const;
    void mark(QVector<bool> &mask, int start, int length) const;

    QPointer<QQuickTextDocument> m_quickDoc;
    int m_baseSize = 16;

    QTextCharFormat m_heading[7];
    QTextCharFormat m_marker, m_bold, m_italic, m_strike, m_highlight, m_code, m_codeBlock,
        m_fence, m_link, m_url, m_wiki, m_tag, m_quote, m_quoteMarker, m_listMarker, m_taskOpen,
        m_taskDone, m_doneText, m_rule;
};
