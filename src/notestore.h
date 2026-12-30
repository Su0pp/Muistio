#pragma once

#include "notehistory.h"

#include <QAbstractListModel>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHash>
#include <QSet>
#include <QSettings>
#include <QTimer>
#include <QVector>

#include <functional>

// Plain-folder note store: every .md file under rootPath is a note,
// every (non-hidden) directory is a folder. Exposed to QML as a flattened
// tree list model.
class NoteStore : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString rootPath READ rootPath NOTIFY rootPathChanged)
    Q_PROPERTY(int noteCount READ noteCount NOTIFY noteCountChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(QVariantList pinned READ pinned NOTIFY pinnedChanged)
    // "name", "edited" or "created"; with "Reversed" for Z to A or oldest first
    Q_PROPERTY(QString sortOrder READ sortOrder WRITE setSortOrder NOTIFY sortOrderChanged)
    Q_PROPERTY(QString dailyFolder READ dailyFolder NOTIFY dailyFolderChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        PathRole,
        IsDirRole,
        DepthRole,
        ExpandedRole,
        HasChildrenRole,
        SnippetRole,
        TasksDoneRole,
        TasksTotalRole
    };

    explicit NoteStore(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString rootPath() const { return m_root; }
    int noteCount() const { return m_noteCount; }
    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    QString sortOrder() const { return m_sortOrder; }
    void setSortOrder(const QString &order);

    Q_INVOKABLE QString readNote(const QString &path);
    Q_INVOKABLE bool writeNote(const QString &path, const QString &text);
    Q_INVOKABLE QString createNote(const QString &where);
    Q_INVOKABLE QString createFolder(const QString &where);
    Q_INVOKABLE QString rename(const QString &path, const QString &newName);
    // moves a note or folder into another folder ("" for the notes folder itself)
    Q_INVOKABLE QString move(const QString &path, const QString &destFolder);
    // every folder in the notes folder (the notes folder itself first)
    Q_INVOKABLE QStringList allFolders() const;
    Q_INVOKABLE bool trash(const QString &path);
    // what's in the trash from the notes folder, newest first:
    // [{id, name, path, folder, kind: note|folder|image|file, file, deleted (ms), notes}]
    Q_INVOKABLE QVariantList trashItems() const;
    // a trashed note's text, or the names in a trashed folder
    Q_INVOKABLE QString trashText(const QString &id) const;
    // back to where it was; returns its path
    Q_INVOKABLE QString restoreFromTrash(const QString &id);
    // for good, with their history; returns how many went
    Q_INVOKABLE int deleteFromTrash(const QStringList &ids);

    Q_INVOKABLE void toggleExpanded(const QString &path);
    Q_INVOKABLE void expandTo(const QString &path);
    Q_INVOKABLE int indexOf(const QString &path) const;

    Q_INVOKABLE bool exists(const QString &path) const;
    Q_INVOKABLE bool isDir(const QString &path) const;
    Q_INVOKABLE QString baseName(const QString &path) const;
    Q_INVOKABLE QString relativeFolder(const QString &path) const;

    Q_INVOKABLE void setOpenNote(const QString &path);
    // switch to another notes folder (creates it if needed)
    Q_INVOKABLE bool setRootPath(const QString &path);
    Q_INVOKABLE void showInFileManager(const QString &path);

    // links & tasks
    Q_INVOKABLE QString resolveWikiLink(const QString &target, const QString &fromPath = {}) const;
    Q_INVOKABLE QString resolveRelative(const QString &link, const QString &fromPath) const;
    Q_INVOKABLE QString findFile(const QString &name, const QString &fromPath = {}) const;
    Q_INVOKABLE QString createNamedNote(const QString &name, const QString &where = {});
    Q_INVOKABLE int taskCharPos(const QString &text, int ordinal) const;
    // {done, total}
    Q_INVOKABLE QVariantMap taskStats(const QString &text) const;
    // ticks or unticks every task under a heading (by its place in outline()), or in
    // the whole note with -1; returns the replacements to make: [{start, length, replacement}]
    Q_INVOKABLE QVariantList setAllTasks(const QString &text, int heading, bool done) const;
    // the lines of finished tasks, with what's under them. A finished task with
    // something still open under it isn't one of them.
    static QSet<int> doneLines(const QStringList &lines);
    // every task in every note, for the tasks view: [{path, name, folder, done,
    // total, tasks: [{ordinal, text, done, indent, heading, level, section,
    // sectionDone, sectionTotal, due}]}].
    // The query takes text and tag: / path: / file: filters, like search.
    Q_INVOKABLE QVariantList taskList(const QString &query) const;
    // ticks or unticks a task from outside the note; `text` guards against the
    // note having changed since the list was made
    Q_INVOKABLE bool setTaskDone(const QString &path, int ordinal, const QString &text, bool done);
    // due dates: iso is "2026-12-31", or empty for none
    Q_INVOKABLE bool setTaskDue(const QString &path, int ordinal, const QString &text, const QString &iso);
    // the days of a month with open tasks due: [{day, tasks: [text]}]
    Q_INVOKABLE QVariantList dueDays(int year, int month) const;
    Q_INVOKABLE QString dueLabel(const QString &iso) const;
    Q_INVOKABLE QVariantList dueSuggestions(const QString &query) const;
    // quick capture: adds text to today's note or another one, as the settings say.
    // `to` names a note; empty is the usual place. Returns {ok, name}.
    Q_INVOKABLE QVariantMap capture(const QString &text, const QString &to = {});
    // how it would be added: {text, iso, name}
    Q_INVOKABLE QVariantMap capturePreview(const QString &text) const;
    // where a capture goes when another Muistio is running (set by main)
    std::function<QVariantMap(const QString &, const QString &)> captureElsewhere;
    // what a link to a note leads to: {path, title, folder, text, more}; empty for other links
    Q_INVOKABLE QVariantMap linkPreview(const QString &link, const QString &fromPath) const;
    // a note's lines without front matter, or just the ones under a heading
    static QStringList noteSection(const QString &text, const QString &heading, bool *found);
    Q_INVOKABLE QString linkAt(const QString &text, int pos) const;
    Q_INVOKABLE bool isInside(const QString &path) const { return insideRoot(path); }
    // files opened from outside the notes folder (file manager, command line)
    Q_INVOKABLE QString openExternal(const QString &path);
    Q_INVOKABLE bool isExternal(const QString &path) const;
    Q_INVOKABLE QString folderLabel(const QString &path) const;
    Q_INVOKABLE QStringList takePendingOpens();
    void requestOpen(const QStringList &paths, bool pending);

    // index-backed queries
    Q_INVOKABLE QVariantList backlinks(const QString &path) const;
    Q_INVOKABLE QVariantList outgoingLinks(const QString &path) const;
    Q_INVOKABLE QVariantList unlinkedMentions(const QString &path) const;
    Q_INVOKABLE QVariantList searchNotes(const QString &query, int limit = 30) const;
    // full-text search with options {caseSensitive, wholeWord, regex} and
    // tag: / path: / file: filters; with replace set, matches carry their replacement
    Q_INVOKABLE QVariantMap searchAll(const QString &query, const QVariantMap &options,
                                      const QVariant &replace = QVariant()) const;
    // find in one text (no filters), for find-in-note
    Q_INVOKABLE QVariantMap matchText(const QString &text, const QString &query, const QVariantMap &options,
                                      const QVariant &replace = QVariant()) const;
    // replace in every matching note (or only in `paths`, if given); undoable with undoReplace
    Q_INVOKABLE QVariantMap replaceInNotes(const QString &query, const QVariantMap &options,
                                           const QString &replacement, const QStringList &paths = {});
    Q_INVOKABLE QVariantMap undoReplace();
    NoteHistory *history() { return &m_history; }
    // puts an older version back (the current text is kept in history first)
    Q_INVOKABLE bool restoreVersion(const QString &path, const QString &id);
    Q_INVOKABLE void copyText(const QString &text) const;
    // {words, chars, charsNoSpaces, minutes}: words are runs of text with a
    // letter or digit in them (so "-", "#" and "[ ]" don't count); front
    // matter is left out; reading time at 230 words a minute
    Q_INVOKABLE QVariantMap textStats(const QString &text) const;
    Q_INVOKABLE bool ensureDir(const QString &path) const { return QDir().mkpath(path); }
    Q_INVOKABLE bool canUndoReplace() const { return !m_replaceBackup.isEmpty(); }
    Q_INVOKABLE QVariantList recentNotes() const;
    Q_INVOKABLE void addRecent(const QString &path);
    // tags
    Q_INVOKABLE QVariantList allTags() const;
    Q_INVOKABLE QStringList tagsOf(const QString &path) const;
    Q_INVOKABLE QString tagAt(const QString &text, int pos) const;

    // pins
    QVariantList pinned() const;
    Q_INVOKABLE bool isPinned(const QString &path) const;
    Q_INVOKABLE void togglePin(const QString &path);

    // outline: [{level, text, pos, done, total}]; done/total count the tasks
    // under the heading, subheadings included
    Q_INVOKABLE static QVariantList outline(const QString &text);

    // templates: notes in the templates folder, copied into new notes
    QString templateFolder() const;
    bool inTemplates(const QString &path) const;
    Q_INVOKABLE QVariantList templates() const;
    Q_INVOKABLE QVariantMap fillTemplate(const QString &templatePath, const QString &notePath) const;
    Q_INVOKABLE QString createFromTemplate(const QString &templatePath, const QString &title, const QString &where);
    Q_INVOKABLE QString saveAsTemplate(const QString &name, const QString &text);
    Q_INVOKABLE bool addExampleTemplates();
    // the note for "muistio --new": opens it if it's already there
    Q_INVOKABLE QString quickNote(const QString &title, const QString &templateName);
    // where typing should start in the note just created, once; -1 if there wasn't one
    Q_INVOKABLE int takeNewCursor();

    // daily notes
    QString dailyFolder() const;
    Q_INVOKABLE QString dailyNotePath(const QString &isoDate) const;
    Q_INVOKABLE QString openDailyNote(const QString &isoDate);
    Q_INVOKABLE QVariantList dailyNoteDays(int year, int month) const;
    Q_INVOKABLE QString adjacentDailyNote(const QString &path, int direction) const;
    Q_INVOKABLE bool isDailyNote(const QString &path) const;

    // graph: {nodes:[{path,name,degree,unresolved}], edges:[[a,b],...]}
    // Options: unresolved, unlinked (bool), query (search filters or part of a name),
    // center + depth (local graph), groupBy ("folder" | "tag").
    // Each node's `group` is an index into `groups`, whose order is the same in every
    // graph; groups.size() means some other group, -1 none.
    Q_INVOKABLE QVariantMap graphData(const QVariantMap &options) const;

    // attachments
    Q_INVOKABLE QString attachmentFolder() const;
    Q_INVOKABLE QString pasteClipboardAttachment(const QString &notePath);
    Q_INVOKABLE QString importFiles(const QVariantList &urls, const QString &notePath);

    Q_INVOKABLE QString linkTextFor(const QString &path, const QString &fromPath) const;

    Q_INVOKABLE QVariant setting(const QString &key, const QVariant &def = {}) const;
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);

signals:
    void openRequested(const QStringList &paths);
    void rootPathChanged();
    void noteCountChanged();
    void filterChanged();
    void errorOccurred(const QString &message);
    void pathMoved(const QString &oldPath, const QString &newPath);
    void pathRemoved(const QString &path);
    void noteChangedOnDisk(const QString &path);
    void indexChanged();
    void pinnedChanged();
    void dailyFolderChanged();
    void sortOrderChanged();
    void trashed(const QString &id, const QString &name);
    void aboutToModifyFiles();

private:
    struct Node {
        QString path;
        QString name;
        bool isDir = false;
        int depth = 0;
        bool expanded = false;
        bool hasChildren = false;
        QString snippet;
        bool operator==(const Node &o) const
        {
            return path == o.path && name == o.name && isDir == o.isDir && depth == o.depth
                && expanded == o.expanded && hasChildren == o.hasChildren && snippet == o.snippet;
        }
    };

    struct NoteInfo {
        QString path;
        QString name;
        qint64 mtime = 0;
        QString text;
        QStringList links; // raw targets: wiki names, or "md:" + relative path
        QStringList tags;  // without '#', original case
        int tasksDone = 0;
        int tasksTotal = 0;
    };

    struct Task {
        int ordinal = 0;
        int markPos = 0; // the space or x between the brackets
        bool done = false;
        int indent = 0;
        int textPos = 0;
        QString text; // after the checkbox, as written
        // as shown in lists: without Markdown and its due date
        QString plain() const;
    };
    bool changeTask(const QString &path, int ordinal, const QString &text,
                    const std::function<QString(const QString &, const Task &)> &change);
    static QString addCaptured(const QString &note, const QString &line, const QString &heading);
    static QVector<Task> parseTasks(const QString &text);
    static QString plainText(QString markdown);

    static QStringList parseTags(const QString &text);
    void movePinned(const QString &oldPath, const QString &newPath);
    void removePinned(const QString &path);
    QString attachmentDir() const;
    QString uniqueFilePath(const QString &dir, const QString &fileName) const;
    QString embedFor(const QString &path) const;

    static QStringList parseLinks(const QString &text);
    QString resolveRaw(const QString &raw, const QString &fromPath) const;
    void indexFile(const QString &path, qint64 mtime, const QString &text);
    QString snippetFor(const QString &text, const QString &needle) const;
    int updateLinksForMoves(const QHash<QString, QString> &moves);
    QString relocate(const QString &source, const QString &target, bool external);

    void rebuild();
    bool walk(const QString &dirPath, int depth, QVector<Node> &out) const;
    bool dirHasChildren(const QString &dirPath) const;
    void refreshWatches();
    QString dirFor(const QString &where) const;
    QString uniquePath(const QString &dir, const QString &base, const QString &suffix) const;
    bool isNoteFile(const QFileInfo &fi) const;
    bool insideRoot(const QString &path) const;
    void loadExpanded();
    void saveExpanded();
    void onFileChanged(const QString &path);
    static QString readFile(const QString &path, bool *ok = nullptr);

    QString m_root;
    QString m_filter;
    QString m_openNote;
    QSet<QString> m_external;
    QStringList m_pendingOpens;
    int m_newCursor = -1;
    QString m_sortOrder;
    // Saving replaces the file, which resets the file system's creation date,
    // so when each note was made is kept here: path -> ms
    QHash<QString, qint64> m_created;
    bool m_createdDirty = false;
    static QString createdFile();
    void loadCreated();
    void saveCreated();
    void setCreated(const QString &path, qint64 ms);
    bool writeNew(const QString &path, const QString &text, int cursor);
    static QString fileNameFor(const QString &title);
    void moveTemplateSettings(const QString &source, const QString &target);
    struct ReplaceBackup { QString before; QString after; };
    QHash<QString, ReplaceBackup> m_replaceBackup; // last replace across notes
    int m_noteCount = 0;
    QVector<Node> m_nodes;
    QSet<QString> m_expanded;
    QHash<QString, QStringList> m_nameIndex;
    QHash<QString, NoteInfo> m_notes;
    QTimer m_indexSignal; // lower-case base name -> note paths
    QHash<QString, QString> m_lastKnown; // path -> content we last read or wrote
    QFileSystemWatcher m_watcher;
    QTimer m_rebuildTimer;
    mutable QSettings m_settings;
    NoteHistory m_history{&m_settings};
};
