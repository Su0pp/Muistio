#pragma once

#include <QObject>
#include <QVariantMap>

class NoteStore;

// Exports a note as PDF or HTML, rendered the same way as the reading view.
class Exporter : public QObject
{
    Q_OBJECT
public:
    explicit Exporter(NoteStore *store, QObject *parent = nullptr);

    // options: { format: "pdf"|"html", light: bool, pageSize: "a4"|"letter",
    //            includeTitle: bool, fontSize: int }
    // Returns "" on success, or what went wrong.
    Q_INVOKABLE QString exportNote(const QString &notePath, const QString &outFile, const QVariantMap &options);
    // where an export of this note goes by default (the last folder used, or Documents)
    Q_INVOKABLE QString suggestedPath(const QString &notePath, const QString &format) const;
    Q_INVOKABLE QString urlToPath(const QUrl &url) const;

private:
    NoteStore *m_store;
};
