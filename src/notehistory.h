#pragma once

#include <QObject>
#include <QVariantList>

class QSettings;

// Local snapshots of notes, kept outside the notes folder in
// ~/.local/share/Muistio/history/<notes folder id>/<note path>/<time>-<reason>.md
//
// A snapshot is the text a note had at some moment. While you write, the text
// from before is kept at most every few minutes (the interval in Settings), so
// the history shows how the note looked at the start of each stretch of
// editing. Bigger changes (replace across notes, link updates, restoring, a
// change made outside Muistio) always keep the text from just before.
class NoteHistory : public QObject
{
    Q_OBJECT
public:
    explicit NoteHistory(QSettings *settings, QObject *parent = nullptr);

    void setRoot(const QString &root);

    // keeps `text` as a version of `path`, unless history is off, it's the
    // same as the newest version, or (unless forced) the newest is recent
    bool snapshot(const QString &path, const QString &text, const QString &reason, bool force = false);
    // a note or folder moved: its history goes along
    void moved(const QString &from, const QString &to);

    // newest first: [{id, time (ms), reason, words, chars}]
    Q_INVOKABLE QVariantList versions(const QString &path) const;
    Q_INVOKABLE QString versionText(const QString &id) const;
    Q_INVOKABLE bool deleteVersion(const QString &id);
    // when the oldest version is from (ms), or 0
    qint64 oldest(const QString &path) const;
    Q_INVOKABLE int clear(const QString &path);
    // line diff from a to b: [{kind: "same"|"add"|"del"|"skip", text, oldLine, newLine, count}]
    // with unchanged stretches beyond `context` lines folded into "skip" rows
    Q_INVOKABLE QVariantList diff(const QString &a, const QString &b, int context = 3) const;
    // {added, removed} lines from a to b
    Q_INVOKABLE QVariantMap diffStats(const QString &a, const QString &b) const;
    // where the history lives, for "show in file manager"
    Q_INVOKABLE QString folder() const { return m_base; }

private:
    QString dirFor(const QString &path) const;
    void prune(const QString &dir) const;
    bool enabled() const;

    QSettings *m_settings;
    QString m_root;
    QString m_base; // history/<root id>
};
