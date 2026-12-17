#include "notestore.h"

#include <QCollator>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QSaveFile>
#include <QUrl>
#include <algorithm>

NoteStore::NoteStore(QObject *parent)
    : QAbstractListModel(parent)
    , m_settings(QStringLiteral("Muistio"), QStringLiteral("Muistio"))
{
    QString root = m_settings.value(QStringLiteral("notesDir"),
                                    QDir::homePath() + QStringLiteral("/Notes")).toString();
    if (root.startsWith(QStringLiteral("~/")))
        root = QDir::homePath() + root.mid(1);
    m_root = QDir::cleanPath(QDir(root).absolutePath());
    if (!QDir().mkpath(m_root))
        QTimer::singleShot(0, this, [this] {
            emit errorOccurred(tr("Couldn't create the notes folder %1").arg(m_root));
        });

    loadExpanded();

    m_rebuildTimer.setSingleShot(true);
    m_rebuildTimer.setInterval(150);
    connect(&m_rebuildTimer, &QTimer::timeout, this, &NoteStore::rebuild);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this,
            [this](const QString &) { m_rebuildTimer.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &NoteStore::onFileChanged);

    rebuild();
}

// ---------------------------------------------------------------- model

int NoteStore::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_nodes.size();
}

QVariant NoteStore::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_nodes.size())
        return {};
    const Node &n = m_nodes.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole: return n.name;
    case PathRole: return n.path;
    case IsDirRole: return n.isDir;
    case DepthRole: return n.depth;
    case ExpandedRole: return n.expanded;
    case HasChildrenRole: return n.hasChildren;
    }
    return {};
}

QHash<int, QByteArray> NoteStore::roleNames() const
{
    return {
        {NameRole, "name"},
        {PathRole, "path"},
        {IsDirRole, "isDir"},
        {DepthRole, "depth"},
        {ExpandedRole, "expanded"},
        {HasChildrenRole, "hasChildren"},
    };
}

void NoteStore::setFilter(const QString &filter)
{
    const QString f = filter.trimmed();
    if (f == m_filter)
        return;
    m_filter = f;
    rebuild();
    emit filterChanged();
}

// ---------------------------------------------------------------- tree

bool NoteStore::isNoteFile(const QFileInfo &fi) const
{
    if (!fi.isFile())
        return false;
    const QString s = fi.suffix().toLower();
    return s == QLatin1String("md") || s == QLatin1String("markdown");
}

bool NoteStore::insideRoot(const QString &path) const
{
    const QString p = QDir::cleanPath(path);
    return p == m_root || p.startsWith(m_root + QLatin1Char('/'));
}

bool NoteStore::dirHasChildren(const QString &dirPath) const
{
    QDirIterator it(dirPath, QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        if (fi.fileName().startsWith(QLatin1Char('.')))
            continue;
        if (fi.isDir() || isNoteFile(fi))
            return true;
    }
    return false;
}

bool NoteStore::walk(const QString &dirPath, int depth, QVector<Node> &out) const
{
    QDir dir(dirPath);
    const QFileInfoList entries =
        dir.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::NoSort);

    QVector<QFileInfo> dirs, files;
    for (const QFileInfo &fi : entries) {
        if (fi.fileName().startsWith(QLatin1Char('.')))
            continue;
        if (fi.isDir())
            dirs << fi;
        else if (isNoteFile(fi))
            files << fi;
    }

    QCollator col;
    col.setNumericMode(true);
    col.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(dirs.begin(), dirs.end(), [&](const QFileInfo &a, const QFileInfo &b) {
        return col.compare(a.fileName(), b.fileName()) < 0;
    });
    std::sort(files.begin(), files.end(), [&](const QFileInfo &a, const QFileInfo &b) {
        return col.compare(a.completeBaseName(), b.completeBaseName()) < 0;
    });

    const bool filtering = !m_filter.isEmpty();
    bool any = false;

    for (const QFileInfo &d : dirs) {
        Node n;
        n.path = d.absoluteFilePath();
        n.name = d.fileName();
        n.isDir = true;
        n.depth = depth;
        n.expanded = filtering || m_expanded.contains(n.path);
        n.hasChildren = dirHasChildren(n.path);
        const int pos = out.size();
        out.append(n);
        bool sub = false;
        if (n.expanded)
            sub = walk(n.path, depth + 1, out);
        if (filtering) {
            const bool selfMatch = n.name.contains(m_filter, Qt::CaseInsensitive);
            if (!sub && !selfMatch)
                out.resize(pos);
            else
                any = true;
        } else {
            any = true;
        }
    }

    for (const QFileInfo &f : files) {
        const QString name = f.completeBaseName();
        if (filtering && !name.contains(m_filter, Qt::CaseInsensitive))
            continue;
        Node n;
        n.path = f.absoluteFilePath();
        n.name = name;
        n.depth = depth;
        out.append(n);
        any = true;
    }
    return any;
}

void NoteStore::rebuild()
{
    QVector<Node> nodes;
    walk(m_root, 0, nodes);
    if (nodes != m_nodes) {
        beginResetModel();
        m_nodes = nodes;
        endResetModel();
    }
    refreshWatches();
}

void NoteStore::refreshWatches()
{
    QStringList dirs{m_root};
    int notes = 0;
    QDirIterator it(m_root, QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        const QString rel = p.mid(m_root.size() + 1);
        if (rel.startsWith(QLatin1Char('.')) || rel.contains(QLatin1String("/.")))
            continue;
        const QFileInfo fi = it.fileInfo();
        if (fi.isDir())
            dirs << p;
        else if (isNoteFile(fi))
            ++notes;
    }

    const QStringList watched = m_watcher.directories();
    const QSet<QString> want(dirs.begin(), dirs.end());
    const QSet<QString> have(watched.begin(), watched.end());
    QStringList toRemove, toAdd;
    for (const QString &d : have)
        if (!want.contains(d))
            toRemove << d;
    for (const QString &d : want)
        if (!have.contains(d))
            toAdd << d;
    if (!toRemove.isEmpty())
        m_watcher.removePaths(toRemove);
    if (!toAdd.isEmpty())
        m_watcher.addPaths(toAdd);

    if (notes != m_noteCount) {
        m_noteCount = notes;
        emit noteCountChanged();
    }
}

void NoteStore::toggleExpanded(const QString &path)
{
    if (m_expanded.contains(path))
        m_expanded.remove(path);
    else
        m_expanded.insert(path);
    saveExpanded();
    rebuild();
}

void NoteStore::expandTo(const QString &path)
{
    QString d = QFileInfo(path).isDir() ? QDir::cleanPath(path) : QFileInfo(path).absolutePath();
    bool changed = false;
    while (insideRoot(d) && d != m_root) {
        if (!m_expanded.contains(d)) {
            m_expanded.insert(d);
            changed = true;
        }
        d = QFileInfo(d).absolutePath();
    }
    if (changed) {
        saveExpanded();
        rebuild();
    }
}

int NoteStore::indexOf(const QString &path) const
{
    for (int i = 0; i < m_nodes.size(); ++i)
        if (m_nodes.at(i).path == path)
            return i;
    return -1;
}

void NoteStore::loadExpanded()
{
    const QStringList rel = m_settings.value(QStringLiteral("expanded")).toStringList();
    for (const QString &r : rel)
        m_expanded.insert(QDir::cleanPath(m_root + QLatin1Char('/') + r));
}

void NoteStore::saveExpanded()
{
    QStringList rel;
    for (const QString &p : std::as_const(m_expanded))
        if (insideRoot(p) && p != m_root)
            rel << p.mid(m_root.size() + 1);
    rel.sort();
    m_settings.setValue(QStringLiteral("expanded"), rel);
}

// ---------------------------------------------------------------- files

QString NoteStore::readFile(const QString &path, bool *ok)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (ok)
            *ok = false;
        return {};
    }
    if (ok)
        *ok = true;
    return QString::fromUtf8(f.readAll());
}

QString NoteStore::readNote(const QString &path)
{
    bool ok = false;
    const QString text = readFile(path, &ok);
    if (!ok) {
        emit errorOccurred(tr("Couldn't open %1").arg(QFileInfo(path).fileName()));
        return {};
    }
    m_lastKnown.insert(path, text);
    return text;
}

bool NoteStore::writeNote(const QString &path, const QString &text)
{
    if (!insideRoot(path))
        return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        emit errorOccurred(tr("Couldn't save %1").arg(QFileInfo(path).fileName()));
        return false;
    }
    f.write(text.toUtf8());
    if (!f.commit()) {
        emit errorOccurred(tr("Couldn't save %1").arg(QFileInfo(path).fileName()));
        return false;
    }
    m_lastKnown.insert(path, text);
    // QSaveFile replaces the file, which drops it from the watcher.
    if (path == m_openNote && !m_watcher.files().contains(path))
        m_watcher.addPath(path);
    return true;
}

void NoteStore::onFileChanged(const QString &path)
{
    QTimer::singleShot(120, this, [this, path] {
        if (path != m_openNote || !QFileInfo::exists(path))
            return;
        if (!m_watcher.files().contains(path))
            m_watcher.addPath(path);
        bool ok = false;
        const QString text = readFile(path, &ok);
        if (!ok || m_lastKnown.value(path) == text)
            return;
        m_lastKnown.insert(path, text);
        emit noteChangedOnDisk(path);
    });
}

void NoteStore::setOpenNote(const QString &path)
{
    if (!m_openNote.isEmpty() && m_watcher.files().contains(m_openNote))
        m_watcher.removePath(m_openNote);
    m_openNote = path;
    if (!path.isEmpty() && QFileInfo::exists(path))
        m_watcher.addPath(path);
}

QString NoteStore::dirFor(const QString &where) const
{
    if (where.isEmpty() || !insideRoot(where))
        return m_root;
    const QFileInfo fi(where);
    if (fi.isDir())
        return QDir::cleanPath(fi.absoluteFilePath());
    return fi.absolutePath();
}

QString NoteStore::uniquePath(const QString &dir, const QString &base, const QString &suffix) const
{
    QString p = dir + QLatin1Char('/') + base + suffix;
    for (int i = 2; QFileInfo::exists(p); ++i)
        p = dir + QLatin1Char('/') + base + QLatin1Char(' ') + QString::number(i) + suffix;
    return p;
}

QString NoteStore::createNote(const QString &where)
{
    const QString dir = dirFor(where);
    const QString path = uniquePath(dir, tr("Untitled"), QStringLiteral(".md"));
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        emit errorOccurred(tr("Couldn't create a note in %1").arg(dir));
        return {};
    }
    f.close();
    m_lastKnown.insert(path, QString());
    expandTo(path);
    rebuild();
    return path;
}

QString NoteStore::createFolder(const QString &where)
{
    const QString dir = dirFor(where);
    const QString path = uniquePath(dir, tr("New folder"), QString());
    if (!QDir().mkpath(path)) {
        emit errorOccurred(tr("Couldn't create a folder in %1").arg(dir));
        return {};
    }
    expandTo(path);
    rebuild();
    return path;
}

QString NoteStore::rename(const QString &path, const QString &newName)
{
    QString name = newName.trimmed();
    const QFileInfo fi(path);
    if (!fi.exists() || !insideRoot(path) || path == m_root)
        return {};
    if (name.isEmpty()) {
        emit errorOccurred(tr("The name can't be empty"));
        return {};
    }
    if (name.contains(QLatin1Char('/')) || name.startsWith(QLatin1Char('.'))) {
        emit errorOccurred(tr("Names can't contain “/” or start with a dot"));
        return {};
    }

    QString target;
    if (fi.isDir()) {
        target = fi.absolutePath() + QLatin1Char('/') + name;
    } else {
        const QString suffix = fi.suffix();
        if (name.endsWith(QLatin1Char('.') + suffix, Qt::CaseInsensitive))
            name.chop(suffix.size() + 1);
        if (name.isEmpty())
            return {};
        target = fi.absolutePath() + QLatin1Char('/') + name + QLatin1Char('.') + suffix;
    }
    target = QDir::cleanPath(target);
    const QString source = QDir::cleanPath(fi.absoluteFilePath());
    if (target == source)
        return source;
    if (QFileInfo::exists(target) && target.compare(source, Qt::CaseInsensitive) != 0) {
        emit errorOccurred(tr("Something called “%1” already exists here").arg(name));
        return {};
    }

    const bool ok = fi.isDir() ? QDir().rename(source, target) : QFile::rename(source, target);
    if (!ok) {
        emit errorOccurred(tr("Couldn't rename “%1”").arg(fi.fileName()));
        return {};
    }

    const QString prefix = source + QLatin1Char('/');
    if (fi.isDir()) {
        QSet<QString> updated;
        for (const QString &p : std::as_const(m_expanded)) {
            if (p == source)
                updated.insert(target);
            else if (p.startsWith(prefix))
                updated.insert(target + p.mid(source.size()));
            else
                updated.insert(p);
        }
        m_expanded = updated;
        saveExpanded();
    }

    if (m_lastKnown.contains(source))
        m_lastKnown.insert(target, m_lastKnown.take(source));
    if (m_openNote == source)
        setOpenNote(target);
    else if (m_openNote.startsWith(prefix))
        setOpenNote(target + m_openNote.mid(source.size()));

    rebuild();
    emit pathMoved(source, target);
    return target;
}

bool NoteStore::trash(const QString &path)
{
    if (!insideRoot(path) || QDir::cleanPath(path) == m_root)
        return false;
    const QString name = QFileInfo(path).fileName();
    if (!QFile::moveToTrash(path)) {
        emit errorOccurred(tr("Couldn't move “%1” to the trash").arg(name));
        return false;
    }
    const QString prefix = QDir::cleanPath(path) + QLatin1Char('/');
    for (auto it = m_expanded.begin(); it != m_expanded.end();) {
        if (*it == path || it->startsWith(prefix))
            it = m_expanded.erase(it);
        else
            ++it;
    }
    saveExpanded();
    m_lastKnown.remove(path);
    emit pathRemoved(path);
    rebuild();
    return true;
}

// ---------------------------------------------------------------- helpers

bool NoteStore::exists(const QString &path) const
{
    return !path.isEmpty() && QFileInfo::exists(path);
}

bool NoteStore::isDir(const QString &path) const
{
    return QFileInfo(path).isDir();
}

QString NoteStore::baseName(const QString &path) const
{
    const QFileInfo fi(path);
    return fi.isDir() ? fi.fileName() : fi.completeBaseName();
}

QString NoteStore::relativeFolder(const QString &path) const
{
    const QString dir = QFileInfo(path).absolutePath();
    if (!insideRoot(dir) || dir == m_root)
        return {};
    return dir.mid(m_root.size() + 1);
}

void NoteStore::showInFileManager(const QString &path)
{
    const QString dir = path.isEmpty() ? m_root : dirFor(path);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

QVariant NoteStore::setting(const QString &key, const QVariant &def) const
{
    const QVariant v = m_settings.value(key, def);
    switch (def.typeId()) {
    case QMetaType::Bool: return v.toBool();
    case QMetaType::Int:
    case QMetaType::Double: return v.toDouble();
    default: return v;
    }
}

void NoteStore::setSetting(const QString &key, const QVariant &value)
{
    m_settings.setValue(key, value);
}
