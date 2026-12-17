#pragma once

#include <QAbstractListModel>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHash>
#include <QSet>
#include <QSettings>
#include <QTimer>
#include <QVector>

// Plain-folder note store: every .md file under rootPath is a note,
// every (non-hidden) directory is a folder. Exposed to QML as a flattened
// tree list model.
class NoteStore : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString rootPath READ rootPath NOTIFY rootPathChanged)
    Q_PROPERTY(int noteCount READ noteCount NOTIFY noteCountChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        PathRole,
        IsDirRole,
        DepthRole,
        ExpandedRole,
        HasChildrenRole
    };

    explicit NoteStore(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString rootPath() const { return m_root; }
    int noteCount() const { return m_noteCount; }
    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);

    Q_INVOKABLE QString readNote(const QString &path);
    Q_INVOKABLE bool writeNote(const QString &path, const QString &text);
    Q_INVOKABLE QString createNote(const QString &where);
    Q_INVOKABLE QString createFolder(const QString &where);
    Q_INVOKABLE QString rename(const QString &path, const QString &newName);
    Q_INVOKABLE bool trash(const QString &path);

    Q_INVOKABLE void toggleExpanded(const QString &path);
    Q_INVOKABLE void expandTo(const QString &path);
    Q_INVOKABLE int indexOf(const QString &path) const;

    Q_INVOKABLE bool exists(const QString &path) const;
    Q_INVOKABLE bool isDir(const QString &path) const;
    Q_INVOKABLE QString baseName(const QString &path) const;
    Q_INVOKABLE QString relativeFolder(const QString &path) const;

    Q_INVOKABLE void setOpenNote(const QString &path);
    Q_INVOKABLE void showInFileManager(const QString &path);

    Q_INVOKABLE QVariant setting(const QString &key, const QVariant &def = {}) const;
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);

signals:
    void rootPathChanged();
    void noteCountChanged();
    void filterChanged();
    void errorOccurred(const QString &message);
    void pathMoved(const QString &oldPath, const QString &newPath);
    void pathRemoved(const QString &path);
    void noteChangedOnDisk(const QString &path);

private:
    struct Node {
        QString path;
        QString name;
        bool isDir = false;
        int depth = 0;
        bool expanded = false;
        bool hasChildren = false;
        bool operator==(const Node &o) const
        {
            return path == o.path && name == o.name && isDir == o.isDir && depth == o.depth
                && expanded == o.expanded && hasChildren == o.hasChildren;
        }
    };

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
    int m_noteCount = 0;
    QVector<Node> m_nodes;
    QSet<QString> m_expanded;
    QHash<QString, QString> m_lastKnown; // path -> content we last read or wrote
    QFileSystemWatcher m_watcher;
    QTimer m_rebuildTimer;
    mutable QSettings m_settings;
};
