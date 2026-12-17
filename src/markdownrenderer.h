#pragma once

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

    // index of the task (checkbox list item) at a document position, or -1
    Q_INVOKABLE int taskIndexAt(int pos) const;
    Q_INVOKABLE int blockStart(int pos) const;
    Q_INVOKABLE QVariantList headingPositions() const;

signals:
    void textDocumentChanged();
    void markdownChanged();
    void notePathChanged();
    void baseFontSizeChanged();
    void contentWidthChanged();
    void rendered();

private:
    void render();
    QString preprocess(const QString &md) const;
    QString transformInline(const QString &segment) const;
    void style(QTextDocument *doc) const;
    void applySentinels(QTextDocument *doc, QChar open, QChar close, int kind) const;

    static NoteStore *s_store;
    QPointer<QQuickTextDocument> m_quickDoc;
    QString m_markdown;
    QString m_notePath;
    int m_baseSize = 16;
    qreal m_width = 600;
    QTimer m_timer;
};
