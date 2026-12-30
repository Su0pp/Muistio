#include "notestore.h"
#include "duedate.h"
#include "search.h"
#include "templates.h"
#include "trash.h"

#include <QCollator>
#include <QDate>
#include <QDateTime>
#include <QLocale>
#include <QMap>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QImage>
#include <QJSValue>
#include <QMimeData>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>

// Every note goes through the functions below, so those look at a line's
// characters before trying a regular expression on it.
static bool isFence(QStringView line)
{
    qsizetype i = 0;
    while (i < line.size() && line[i].isSpace())
        ++i;
    line = line.mid(i);
    return line.startsWith(QLatin1String("```")) || line.startsWith(QLatin1String("~~~"));
}

NoteStore::NoteStore(QObject *parent)
    : QAbstractListModel(parent)
    , m_settings(QStringLiteral("Muistio"), QStringLiteral("Muistio"))
{
    QString root = m_settings.value(QStringLiteral("notesDir"),
                                    QDir::homePath() + QStringLiteral("/Notes")).toString();
    if (root.startsWith(QStringLiteral("~/")))
        root = QDir::homePath() + root.mid(1);
    m_root = QDir::cleanPath(QDir(root).absolutePath());
    m_history.setRoot(m_root);
    if (!QDir().mkpath(m_root))
        QTimer::singleShot(0, this, [this] {
            emit errorOccurred(tr("Couldn't create the notes folder %1").arg(m_root));
        });

    loadExpanded();
    loadCreated();
    m_sortOrder = m_settings.value(QStringLiteral("sortOrder"), QStringLiteral("name")).toString();

    m_rebuildTimer.setSingleShot(true);
    m_rebuildTimer.setInterval(150);
    connect(&m_rebuildTimer, &QTimer::timeout, this, &NoteStore::rebuild);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this,
            [this](const QString &) { m_rebuildTimer.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &NoteStore::onFileChanged);
    m_indexSignal.setSingleShot(true);
    m_indexSignal.setInterval(200);
    connect(&m_indexSignal, &QTimer::timeout, this, &NoteStore::indexChanged);
    connect(this, &NoteStore::indexChanged, this, [this] {
        saveCreated();
        if (!m_nodes.isEmpty()) // checklist progress in the sidebar
            emit dataChanged(index(0), index(int(m_nodes.size()) - 1), {TasksDoneRole, TasksTotalRole});
    });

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
    case SnippetRole: return n.snippet;
    case TasksDoneRole:
    case TasksTotalRole: {
        const auto it = m_notes.constFind(n.path);
        if (n.isDir || it == m_notes.constEnd() || inTemplates(n.path))
            return 0;
        return role == TasksDoneRole ? it->tasksDone : it->tasksTotal;
    }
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
        {SnippetRole, "snippet"},
        {TasksDoneRole, "tasksDone"},
        {TasksTotalRole, "tasksTotal"},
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

void NoteStore::setSortOrder(const QString &order)
{
    if (order == m_sortOrder)
        return;
    m_sortOrder = order;
    m_settings.setValue(QStringLiteral("sortOrder"), order);
    rebuild();
    emit sortOrderChanged();
}

// ---------------------------------------------------------------- creation dates

QString NoteStore::createdFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Muistio/created.json");
}

void NoteStore::loadCreated()
{
    QFile f(createdFile());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    for (auto it = o.begin(); it != o.end(); ++it)
        m_created.insert(it.key(), qint64(it.value().toDouble()));
}

void NoteStore::saveCreated()
{
    if (!m_createdDirty)
        return;
    QJsonObject o;
    for (auto it = m_created.cbegin(); it != m_created.cend(); ++it)
        o.insert(it.key(), double(it.value()));
    QDir().mkpath(QFileInfo(createdFile()).absolutePath());
    QSaveFile f(createdFile());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
        if (f.commit())
            m_createdDirty = false;
    }
}

void NoteStore::setCreated(const QString &path, qint64 ms)
{
    m_created.insert(path, ms);
    m_createdDirty = true;
    m_indexSignal.start(); // saved with the next index update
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
    const bool byEdited = m_sortOrder.startsWith(QLatin1String("edited"));
    const bool byCreated = m_sortOrder.startsWith(QLatin1String("created"));
    const bool reversed = m_sortOrder.endsWith(QLatin1String("Reversed"));
    const auto timeOf = [&](const QFileInfo &fi) {
        if (byCreated)
            return m_created.value(fi.absoluteFilePath());
        const auto it = m_notes.constFind(fi.absoluteFilePath());
        return it != m_notes.constEnd() ? it->mtime : fi.lastModified().toMSecsSinceEpoch();
    };
    std::sort(files.begin(), files.end(), [&](const QFileInfo &a, const QFileInfo &b) {
        if (byEdited || byCreated) {
            const qint64 ta = timeOf(a), tb = timeOf(b);
            if (ta != tb)
                return reversed ? ta < tb : ta > tb;
        }
        const int c = col.compare(a.completeBaseName(), b.completeBaseName());
        return reversed && !byEdited && !byCreated ? c > 0 : c < 0;
    });

    const bool filtering = !m_filter.isEmpty();
    // same syntax as the search panel: text plus tag: / path: / file: filters
    const Search::Query fq = Search::parse(m_filter, Search::Options());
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
            const bool selfMatch = !fq.hasFilters() && fq.hasText() && n.name.contains(fq.text, Qt::CaseInsensitive);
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
        Node n;
        n.path = f.absoluteFilePath();
        if (filtering) {
            const auto it = m_notes.constFind(n.path);
            const QStringList tags = it != m_notes.constEnd() ? it->tags : QStringList();
            if (!Search::passesFilters(fq, name, relativeFolder(n.path), tags))
                continue;
            if (fq.hasText() && !name.contains(fq.text, Qt::CaseInsensitive)) {
                if (it == m_notes.constEnd() || !it->text.contains(fq.text, Qt::CaseInsensitive))
                    continue;
                n.snippet = snippetFor(it->text, fq.text);
            }
        }
        n.name = name;
        n.depth = depth;
        out.append(n);
        any = true;
    }
    return any;
}

void NoteStore::rebuild()
{
    refreshWatches(); // also refreshes the content index, which filtering uses
    QVector<Node> nodes;
    walk(m_root, 0, nodes);
    if (nodes != m_nodes) {
        beginResetModel();
        m_nodes = nodes;
        endResetModel();
    }
}

void NoteStore::refreshWatches()
{
    QStringList dirs{m_root};
    int notes = 0;
    m_nameIndex.clear();
    QSet<QString> seen;
    bool indexDirty = false;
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
        else if (isNoteFile(fi)) {
            ++notes;
            const QString fp = fi.absoluteFilePath();
            m_nameIndex[fi.completeBaseName().toLower()].append(fp);
            seen.insert(fp);
            const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
            if (!m_created.contains(fp)) {
                // first time seeing this note: the earliest sign of it
                qint64 made = mtime;
                const QDateTime birth = fi.birthTime();
                if (birth.isValid())
                    made = qMin(made, birth.toMSecsSinceEpoch());
                const qint64 oldest = m_history.oldest(fp);
                setCreated(fp, oldest > 0 ? qMin(made, oldest) : made);
            }
            const auto ex = m_notes.constFind(fp);
            if (ex == m_notes.constEnd() || ex->mtime != mtime) {
                indexFile(fp, mtime, readFile(fp));
                indexDirty = true;
            }
        }
    }
    for (auto it = m_notes.begin(); it != m_notes.end();) {
        if (!seen.contains(it.key())) {
            it = m_notes.erase(it);
            indexDirty = true;
        } else {
            ++it;
        }
    }
    if (indexDirty)
        m_indexSignal.start();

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
    if (!insideRoot(path) && !isExternal(path))
        return false;
    // keep the text from before this stretch of editing (at most every few minutes)
    {
        QString before = m_lastKnown.value(path);
        if (before.isNull()) {
            const auto it = m_notes.constFind(path);
            if (it != m_notes.constEnd())
                before = it->text;
        }
        if (!before.isEmpty() && before != text)
            m_history.snapshot(path, before, QStringLiteral("edit"));
    }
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
    indexFile(path, QFileInfo(path).lastModified().toMSecsSinceEpoch(), text);
    m_indexSignal.start();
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
        // changed outside Muistio: keep what it was
        m_history.snapshot(path, m_lastKnown.value(path), QStringLiteral("outside"), true);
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
    setCreated(path, QDateTime::currentMSecsSinceEpoch());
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
    const bool external = isExternal(path);
    if (!fi.exists() || (!insideRoot(path) && !external) || path == m_root)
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

    return relocate(source, target, external);
}

QString NoteStore::move(const QString &path, const QString &destFolder)
{
    const QFileInfo fi(path);
    const QString source = QDir::cleanPath(fi.absoluteFilePath());
    const QString dest = QDir::cleanPath(destFolder.isEmpty() ? m_root : destFolder);
    if (!fi.exists() || !insideRoot(source) || source == m_root)
        return {};
    if (!QFileInfo(dest).isDir() || (dest != m_root && !insideRoot(dest)))
        return {};
    if (fi.absolutePath() == dest)
        return source; // already there
    if (fi.isDir() && (dest == source || dest.startsWith(source + QLatin1Char('/')))) {
        emit errorOccurred(tr("A folder can't go inside itself"));
        return {};
    }
    const QString target = dest + QLatin1Char('/') + fi.fileName();
    if (QFileInfo::exists(target)) {
        emit errorOccurred(tr("“%1” already has something called “%2”")
                               .arg(dest == m_root ? tr("Notes") : QFileInfo(dest).fileName(), fi.fileName()));
        return {};
    }
    return relocate(source, target, false);
}

QStringList NoteStore::allFolders() const
{
    QStringList out;
    QDirIterator it(m_root, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = QDir::cleanPath(it.next());
        // skip hidden folders and anything inside them
        if (p.mid(m_root.size()).contains(QLatin1String("/.")))
            continue;
        out << p;
    }
    QCollator c;
    c.setNumericMode(true);
    c.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(out.begin(), out.end(), [&c](const QString &a, const QString &b) { return c.compare(a, b) < 0; });
    out.prepend(m_root);
    return out;
}

// The shared second half of rename and move: links, history, pins, open note.
QString NoteStore::relocate(const QString &source, const QString &target, bool external)
{
    const QFileInfo fi(source);
    emit aboutToModifyFiles(); // lets the editor flush unsaved text first

    // every file that changes path (a folder brings its contents along)
    QHash<QString, QString> moves;
    if (fi.isDir()) {
        moves.insert(source, target);
        QDirIterator it(source, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString p = QDir::cleanPath(it.next());
            moves.insert(p, target + p.mid(source.size()));
        }
    } else {
        moves.insert(source, target);
    }

    // rewrite links while the index and disk still have the old paths
    const bool updateLinks = m_settings.value(QStringLiteral("updateLinks"), true).toBool();
    const int updated = (!updateLinks || external) ? 0 : updateLinksForMoves(moves);
    const bool ok = fi.isDir() ? QDir().rename(source, target) : QFile::rename(source, target);
    if (!ok) {
        emit errorOccurred(tr("Couldn't move “%1”").arg(fi.fileName()));
        return {};
    }
    m_history.moved(source, target);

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
    // the folder it went into opens, so the moved item stays in view
    for (QString d = QFileInfo(target).absolutePath(); d.startsWith(m_root + QLatin1Char('/')); d = QFileInfo(d).absolutePath())
        m_expanded.insert(d);
    saveExpanded();

    for (auto it = moves.cbegin(); it != moves.cend(); ++it) {
        if (m_lastKnown.contains(it.key()))
            m_lastKnown.insert(it.value(), m_lastKnown.take(it.key()));
        if (m_created.contains(it.key()))
            setCreated(it.value(), m_created.take(it.key()));
    }
    if (external) {
        m_external.remove(source);
        m_external.insert(target);
    }
    movePinned(source, target);
    moveTemplateSettings(source, target);
    if (m_openNote == source)
        setOpenNote(target);
    else if (m_openNote.startsWith(prefix))
        setOpenNote(target + m_openNote.mid(source.size()));

    rebuild();
    emit pathMoved(source, target);
    if (updated > 0)
        emit errorOccurred(updated == 1 ? tr("Updated links in 1 note")
                                        : tr("Updated links in %1 notes").arg(updated));
    return target;
}

bool NoteStore::trash(const QString &path)
{
    if (!insideRoot(path) || QDir::cleanPath(path) == m_root)
        return false;
    const QString name = QFileInfo(path).fileName();
    emit aboutToModifyFiles(); // the trashed note should have the latest text
    const QString id = Trash::put(path);
    if (id.isEmpty()) {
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
    removePinned(path);
    emit pathRemoved(path);
    rebuild();
    emit trashed(id, QFileInfo(name).suffix().compare(QLatin1String("md"), Qt::CaseInsensitive) == 0
                         ? QFileInfo(name).completeBaseName() : name);
    return true;
}

static bool isNoteName(const QString &name)
{
    return name.endsWith(QLatin1String(".md"), Qt::CaseInsensitive)
        || name.endsWith(QLatin1String(".markdown"), Qt::CaseInsensitive);
}

QVariantList NoteStore::trashItems() const
{
    static const QStringList images{QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("gif"),
                                    QStringLiteral("webp"), QStringLiteral("svg"), QStringLiteral("bmp"), QStringLiteral("avif")};
    QVariantList out;
    const QVector<Trash::Item> items = Trash::list(m_root);
    for (const Trash::Item &t : items) {
        const QFileInfo was(t.original);
        const bool note = isNoteName(was.fileName());
        QString kind = note ? QStringLiteral("note")
                            : images.contains(was.suffix().toLower()) ? QStringLiteral("image") : QStringLiteral("file");
        int notes = note ? 1 : 0;
        if (QFileInfo(t.file).isDir()) {
            kind = QStringLiteral("folder");
            notes = 0;
            QDirIterator it(t.file, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext())
                notes += isNoteName(it.next()) ? 1 : 0;
        }
        out << QVariantMap{{"id", t.info}, {"name", kind == QLatin1String("note") ? was.completeBaseName() : was.fileName()},
                           {"path", t.original}, {"folder", relativeFolder(t.original)}, {"kind", kind}, {"file", t.file},
                           {"deleted", t.deleted.toMSecsSinceEpoch()}, {"notes", notes}};
    }
    return out;
}

QString NoteStore::trashText(const QString &id) const
{
    const QVector<Trash::Item> items = Trash::list(m_root);
    for (const Trash::Item &t : items) {
        if (t.info != id)
            continue;
        if (!QFileInfo(t.file).isDir())
            return isNoteName(QFileInfo(t.original).fileName()) ? readFile(t.file) : QString();
        QStringList names;
        QDirIterator it(t.file, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            names << it.next().mid(t.file.size() + 1);
        QCollator col;
        col.setNumericMode(true);
        col.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(names.begin(), names.end(), [&col](const QString &a, const QString &b) { return col.compare(a, b) < 0; });
        return names.join(QLatin1Char('\n'));
    }
    return {};
}

QString NoteStore::restoreFromTrash(const QString &id)
{
    const QVector<Trash::Item> items = Trash::list(m_root);
    for (const Trash::Item &t : items) {
        if (t.info != id)
            continue;
        const QString path = Trash::restore(t);
        if (path.isEmpty()) {
            emit errorOccurred(tr("Couldn't restore “%1”").arg(QFileInfo(t.original).fileName()));
            return {};
        }
        expandTo(path);
        rebuild();
        return path;
    }
    emit errorOccurred(tr("That isn't in the trash any more"));
    return {};
}

int NoteStore::deleteFromTrash(const QStringList &ids)
{
    int n = 0;
    const QVector<Trash::Item> items = Trash::list(m_root);
    for (const Trash::Item &t : items) {
        if (!ids.contains(t.info))
            continue;
        QStringList notes; // where the notes in it were
        if (QFileInfo(t.file).isDir()) {
            QDirIterator it(t.file, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext())
                notes << t.original + it.next().mid(t.file.size());
        } else {
            notes << t.original;
        }
        if (!Trash::remove(t)) {
            emit errorOccurred(tr("Couldn't delete “%1”").arg(QFileInfo(t.original).fileName()));
            continue;
        }
        ++n;
        for (const QString &p : std::as_const(notes)) {
            if (QFileInfo::exists(p))
                continue; // there's a new note by that name, and the history is its
            m_history.clear(p);
            if (m_created.remove(p))
                m_createdDirty = true;
        }
    }
    saveCreated();
    return n;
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

QString NoteStore::openExternal(const QString &path)
{
    if (path.isEmpty())
        return {};
    const QFileInfo fi(path);
    const QString p = QDir::cleanPath(fi.absoluteFilePath());
    if (!fi.exists()) {
        emit errorOccurred(tr("“%1” doesn't exist").arg(fi.fileName()));
        return {};
    }
    if (!fi.isFile()) {
        emit errorOccurred(tr("“%1” isn't a file").arg(fi.fileName()));
        return {};
    }
    if (!insideRoot(p))
        m_external.insert(p);
    return p;
}

bool NoteStore::isExternal(const QString &path) const
{
    return m_external.contains(QDir::cleanPath(path));
}

QString NoteStore::folderLabel(const QString &path) const
{
    QString dir = QFileInfo(path).absolutePath();
    const QString home = QDir::homePath();
    if (dir == home)
        return QStringLiteral("~");
    if (dir.startsWith(home + QLatin1Char('/')))
        dir = QStringLiteral("~") + dir.mid(home.size());
    return dir;
}

QStringList NoteStore::takePendingOpens()
{
    QStringList out;
    out.swap(m_pendingOpens);
    return out;
}

void NoteStore::requestOpen(const QStringList &paths, bool pending)
{
    if (pending)
        m_pendingOpens << paths;
    else
        emit openRequested(paths);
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
    // JS arrays arrive as QJSValue, which QSettings can't store
    QVariant v = value;
    if (v.userType() == qMetaTypeId<QJSValue>())
        v = v.value<QJSValue>().toVariant();
    if (v.typeId() == QMetaType::QVariantList) {
        QStringList list;
        for (const QVariant &e : v.toList())
            list << e.toString();
        v = list;
    }
    m_settings.setValue(key, v);
}

// ---------------------------------------------------------------- links

QString NoteStore::resolveWikiLink(const QString &target, const QString &fromPath) const
{
    QString t = target.trimmed();
    if (t.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
        t.chop(3);
    if (t.isEmpty())
        return {};
    const QString fromDir = fromPath.isEmpty() ? QString() : QFileInfo(fromPath).absolutePath();

    auto tryPath = [this](const QString &base) -> QString {
        const QString f = QDir::cleanPath(base + QStringLiteral(".md"));
        return (insideRoot(f) && QFileInfo(f).isFile()) ? f : QString();
    };

    if (t.contains(QLatin1Char('/'))) {
        if (QString r = tryPath(m_root + QLatin1Char('/') + t); !r.isEmpty())
            return r;
        if (!fromDir.isEmpty())
            if (QString r = tryPath(fromDir + QLatin1Char('/') + t); !r.isEmpty())
                return r;
        t = t.section(QLatin1Char('/'), -1);
    }

    const QStringList candidates = m_nameIndex.value(t.toLower());
    if (candidates.isEmpty())
        return {};
    // prefer: same folder, exact case, shortest path
    QString best;
    int bestScore = -1;
    for (const QString &c : candidates) {
        const QFileInfo fi(c);
        int score = 0;
        if (fi.absolutePath() == fromDir)
            score += 4;
        if (fi.completeBaseName() == t)
            score += 2;
        if (best.isEmpty() || score > bestScore
            || (score == bestScore && c.size() < best.size())) {
            best = c;
            bestScore = score;
        }
    }
    return best;
}

QString NoteStore::resolveRelative(const QString &link, const QString &fromPath) const
{
    QString l = link;
    if (l.startsWith(QLatin1String("file:")))
        l = QUrl(l).toLocalFile();
    else
        l = QUrl::fromPercentEncoding(l.toUtf8());
    const int hash = l.indexOf(QLatin1Char('#'));
    if (hash >= 0)
        l.truncate(hash);
    if (l.isEmpty())
        return {};
    if (QDir::isRelativePath(l)) {
        const QString base = fromPath.isEmpty() ? m_root : QFileInfo(fromPath).absolutePath();
        l = base + QLatin1Char('/') + l;
    }
    return QDir::cleanPath(l);
}

QString NoteStore::findFile(const QString &name, const QString &fromPath) const
{
    const QString n = name.trimmed();
    if (n.isEmpty())
        return {};
    QStringList bases;
    if (!fromPath.isEmpty())
        bases << QFileInfo(fromPath).absolutePath();
    bases << m_root;
    for (const QString &b : bases) {
        const QString p = QDir::cleanPath(b + QLatin1Char('/') + n);
        if (QFileInfo(p).isFile())
            return p;
    }
    const QString fileName = n.section(QLatin1Char('/'), -1);
    QDirIterator it(m_root, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        if (p.mid(m_root.size()).contains(QLatin1String("/.")))
            continue;
        if (it.fileName().compare(fileName, Qt::CaseInsensitive) == 0)
            return p;
    }
    return {};
}

QString NoteStore::createNamedNote(const QString &name, const QString &where)
{
    const QString n = fileNameFor(name);
    if (n.isEmpty())
        return createNote(where);
    const QString path = dirFor(where) + QLatin1Char('/') + n + QStringLiteral(".md");
    if (QFileInfo::exists(path))
        return path;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        emit errorOccurred(tr("Couldn't create “%1”").arg(n));
        return {};
    }
    f.close();
    m_lastKnown.insert(path, QString());
    setCreated(path, QDateTime::currentMSecsSinceEpoch());
    expandTo(path);
    rebuild();
    return path;
}

// Task lines, numbered the way the reading view numbers them
QVector<NoteStore::Task> NoteStore::parseTasks(const QString &text)
{
    static const QRegularExpression taskRe(
        QStringLiteral("^((\\s*)(?:>\\s?)*(?:[-*+]|\\d+[.)])\\s+)\\[( |x|X)\\](?=\\s|$)"));
    QVector<Task> out;
    if (!text.contains(QLatin1String("[ ]")) && !text.contains(QLatin1String("[x]"), Qt::CaseInsensitive))
        return out;
    int lineStart = 0;
    bool inFence = false;
    const int n = int(text.size());
    while (lineStart <= n) {
        int lineEnd = int(text.indexOf(QLatin1Char('\n'), lineStart));
        if (lineEnd < 0)
            lineEnd = n;
        const QStringView view = QStringView(text).mid(lineStart, lineEnd - lineStart);
        if (isFence(view)) {
            inFence = !inFence;
        } else if (!inFence && view.contains(QLatin1Char('['))) {
            const QString line = view.toString();
            const auto m = taskRe.match(line);
            if (m.hasMatch()) {
                Task t;
                t.ordinal = int(out.size());
                t.markPos = lineStart + int(m.capturedLength(1)) + 1;
                t.done = m.captured(3) != QLatin1String(" ");
                for (const QChar c : m.captured(2))
                    t.indent += c == QLatin1Char('\t') ? 4 : 1;
                t.textPos = lineStart + int(m.capturedEnd());
                t.text = line.mid(m.capturedEnd()).trimmed();
                out << t;
            }
        }
        lineStart = lineEnd + 1;
    }
    return out;
}

int NoteStore::taskCharPos(const QString &text, int ordinal) const
{
    const QVector<Task> tasks = parseTasks(text);
    return ordinal >= 0 && ordinal < tasks.size() ? tasks[ordinal].markPos : -1;
}

QVariantMap NoteStore::taskStats(const QString &text) const
{
    const QVector<Task> tasks = parseTasks(text);
    const auto done = std::count_if(tasks.cbegin(), tasks.cend(), [](const Task &t) { return t.done; });
    return {{"done", int(done)}, {"total", int(tasks.size())}};
}

QVariantList NoteStore::setAllTasks(const QString &text, int heading, bool done) const
{
    int from = 0, to = int(text.size());
    if (heading >= 0) {
        const QVariantList heads = outline(text);
        if (heading >= heads.size())
            return {};
        const QVariantMap h = heads[heading].toMap();
        from = h.value(QStringLiteral("pos")).toInt();
        for (int i = heading + 1; i < heads.size(); ++i) {
            const QVariantMap next = heads[i].toMap();
            if (next.value(QStringLiteral("level")).toInt() <= h.value(QStringLiteral("level")).toInt()) {
                to = next.value(QStringLiteral("pos")).toInt();
                break;
            }
        }
    }
    QVariantList out;
    const QVector<Task> tasks = parseTasks(text);
    for (const Task &t : tasks)
        if (t.markPos >= from && t.markPos < to && t.done != done)
            out << QVariantMap{{"start", t.markPos}, {"length", 1},
                               {"replacement", done ? QStringLiteral("x") : QStringLiteral(" ")}};
    return out;
}

QSet<int> NoteStore::doneLines(const QStringList &lines)
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
    static const QRegularExpression taskRe(QStringLiteral("^\\s*(?:>\\s?)*(?:[-*+]|\\d+[.)])\\s+\\[( |x|X)\\](?=\\s|$)"));
    const auto indentOf = [](const QString &l) {
        int n = 0;
        for (const QChar c : l) {
            if (c == QLatin1Char(' '))
                ++n;
            else if (c == QLatin1Char('\t'))
                n += 4;
            else
                return n;
        }
        return -1; // blank
    };
    QSet<int> out;
    bool inFence = false;
    for (int i = 0; i < lines.size(); ++i) {
        if (fenceRe.match(lines[i]).hasMatch())
            inFence = !inFence;
        if (inFence)
            continue;
        const auto m = taskRe.match(lines[i]);
        if (!m.hasMatch() || m.captured(1) == QLatin1String(" "))
            continue;
        const int indent = indentOf(lines[i]);
        int end = i + 1; // after the last line that belongs to it
        bool open = false;
        for (int j = i + 1; j < lines.size(); ++j) {
            const int in = indentOf(lines[j]);
            if (in < 0)
                continue; // blank: only if more of the item follows
            if (in <= indent)
                break;
            const auto t = taskRe.match(lines[j]);
            open = open || (t.hasMatch() && t.captured(1) == QLatin1String(" "));
            end = j + 1;
        }
        if (open)
            continue;
        for (int j = i; j < end; ++j)
            out.insert(j);
        i = end - 1;
    }
    return out;
}

// A line of Markdown as plain text, for lists of tasks and headings
QString NoteStore::plainText(QString s)
{
    static const QRegularExpression aliasRe(QStringLiteral("!?\\[\\[[^\\]|\\n]*\\|([^\\]\\n]*)\\]\\]"));
    static const QRegularExpression wikiRe(QStringLiteral("!?\\[\\[([^\\]\\n]*)\\]\\]"));
    static const QRegularExpression linkRe(QStringLiteral("!?\\[([^\\]\\n]*)\\]\\([^)\\n]*\\)"));
    static const QRegularExpression markRe(QStringLiteral("(\\*{1,3}|~~|==|`+)(?=\\S)(.+?)(?<=\\S)\\1"));
    s.replace(aliasRe, QStringLiteral("\\1"));
    s.replace(wikiRe, QStringLiteral("\\1"));
    s.replace(linkRe, QStringLiteral("\\1"));
    for (int i = 0; i < 3; ++i) { // nested: ***bold** and italic*
        const QString before = s;
        s.replace(markRe, QStringLiteral("\\2"));
        if (s == before)
            break;
    }
    return s.trimmed();
}

QVariantList NoteStore::taskList(const QString &query) const
{
    const Search::Query q = Search::parse(query, Search::Options());
    QVector<const NoteInfo *> notes;
    for (const NoteInfo &n : m_notes)
        if (n.tasksTotal > 0 && !inTemplates(n.path) && Search::passesFilters(q, n.name, relativeFolder(n.path), n.tags))
            notes << &n;
    QCollator col;
    col.setNumericMode(true);
    col.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(notes.begin(), notes.end(), [&col](const NoteInfo *a, const NoteInfo *b) {
        const int c = col.compare(a->name, b->name);
        return c != 0 ? c < 0 : a->path < b->path;
    });

    QVariantList out;
    for (const NoteInfo *n : std::as_const(notes)) {
        const QVector<Task> tasks = parseTasks(n->text);
        const QVariantList heads = outline(n->text);
        QVariantList list;
        int h = -1; // the heading the current task is under
        QString heading;
        int level = 0, sectionDone = 0, sectionTotal = 0;
        for (const Task &t : tasks) {
            while (h + 1 < heads.size() && heads[h + 1].toMap().value(QStringLiteral("pos")).toInt() < t.markPos) {
                ++h;
                const QVariantMap hm = heads[h].toMap();
                heading = plainText(hm.value(QStringLiteral("text")).toString());
                level = hm.value(QStringLiteral("level")).toInt();
                sectionDone = hm.value(QStringLiteral("done")).toInt();
                sectionTotal = hm.value(QStringLiteral("total")).toInt();
            }
            const QString plain = t.plain();
            const DueDate::Found due = DueDate::find(t.text);
            if (q.hasText() && !plain.contains(q.text, Qt::CaseInsensitive)
                && !heading.contains(q.text, Qt::CaseInsensitive))
                continue;
            list << QVariantMap{{"ordinal", t.ordinal}, {"text", plain}, {"done", t.done}, {"indent", t.indent},
                                {"heading", heading}, {"level", level}, {"section", h},
                                {"sectionDone", sectionDone}, {"sectionTotal", sectionTotal},
                                {"due", due.valid() ? due.date.toString(Qt::ISODate) : QString()}};
        }
        if (list.isEmpty())
            continue;
        out << QVariantMap{{"path", n->path}, {"name", n->name}, {"folder", relativeFolder(n->path)},
                           {"done", n->tasksDone}, {"total", n->tasksTotal}, {"tasks", list}};
    }
    return out;
}

QString NoteStore::Task::plain() const
{
    return plainText(DueDate::strip(text));
}

bool NoteStore::changeTask(const QString &path, int ordinal, const QString &text,
                           const std::function<QString(const QString &, const Task &)> &change)
{
    emit aboutToModifyFiles(); // the editor saves what's on screen first
    bool ok = false;
    const QString now = readFile(path, &ok);
    if (!ok) {
        emit errorOccurred(tr("Couldn't read “%1”").arg(baseName(path)));
        return false;
    }
    const QVector<Task> tasks = parseTasks(now);
    if (ordinal < 0 || ordinal >= tasks.size() || tasks[ordinal].plain() != text) {
        emit errorOccurred(tr("That note has changed. The list has been updated, try again."));
        emit indexChanged();
        return false;
    }
    const QString changed = change(now, tasks[ordinal]);
    if (changed == now)
        return true;
    if (!writeNote(path, changed))
        return false;
    emit noteChangedOnDisk(path);
    return true;
}

bool NoteStore::setTaskDone(const QString &path, int ordinal, const QString &text, bool done)
{
    return changeTask(path, ordinal, text, [done](QString note, const Task &t) {
        if (t.done != done)
            note[t.markPos] = done ? QLatin1Char('x') : QLatin1Char(' ');
        return note;
    });
}

// ---------------------------------------------------------------- due dates

bool NoteStore::setTaskDue(const QString &path, int ordinal, const QString &text, const QString &iso)
{
    return changeTask(path, ordinal, text, [&iso](const QString &note, const Task &t) {
        int end = int(note.indexOf(QLatin1Char('\n'), t.textPos));
        if (end < 0)
            end = int(note.size());
        return note.left(t.textPos)
               + DueDate::with(note.mid(t.textPos, end - t.textPos), QDate::fromString(iso, Qt::ISODate)) + note.mid(end);
    });
}

QVariantList NoteStore::dueDays(int year, int month) const
{
    const QString prefix = QStringLiteral("%1-%2-").arg(year, 4, 10, QLatin1Char('0')).arg(month, 2, 10, QLatin1Char('0'));
    QMap<int, QStringList> days;
    for (const NoteInfo &n : m_notes) {
        if (n.tasksDone == n.tasksTotal || !n.text.contains(prefix) || inTemplates(n.path))
            continue;
        const QVector<Task> tasks = parseTasks(n.text);
        for (const Task &t : tasks) {
            const DueDate::Found due = t.done ? DueDate::Found() : DueDate::find(t.text);
            if (due.valid() && due.date.year() == year && due.date.month() == month)
                days[due.date.day()] << t.plain();
        }
    }
    QVariantList out;
    for (auto it = days.cbegin(); it != days.cend(); ++it)
        out << QVariantMap{{"day", it.key()}, {"tasks", it.value()}};
    return out;
}

QString NoteStore::dueLabel(const QString &iso) const
{
    const QDate d = QDate::fromString(iso, Qt::ISODate);
    return d.isValid() ? DueDate::label(d, QDate::currentDate()) : QString();
}

QVariantList NoteStore::dueSuggestions(const QString &query) const
{
    return DueDate::suggest(query, QDate::currentDate());
}

// ---------------------------------------------------------------- quick capture

namespace {
// already Markdown: a list item, task, heading, quote or table row
bool isMarkedUp(const QString &line)
{
    static const QRegularExpression re(QStringLiteral("^(?:[-*+]\\s|\\d+[.)]\\s|#{1,6}\\s|>|\\|)"));
    return re.match(line).hasMatch();
}
QString capturedLine(const QString &text, const QString &as)
{
    static const QRegularExpression taskRe(QStringLiteral("^(?:[-*+]|\\d+[.)])\\s+\\[[ xX]\\]\\s"));
    const QString line = text.trimmed();
    if (line.isEmpty())
        return line;
    if (isMarkedUp(line))
        return taskRe.match(line).hasMatch() ? DueDate::resolve(line, QDate::currentDate()) : line;
    if (as == QLatin1String("text"))
        return line;
    if (as == QLatin1String("item"))
        return QStringLiteral("- ") + line;
    return QStringLiteral("- [ ] ") + DueDate::resolve(line, QDate::currentDate());
}
} // namespace

// puts a line at the end of a note, or of the part under a heading
QString NoteStore::addCaptured(const QString &note, const QString &line, const QString &heading)
{
    static const QRegularExpression itemRe(QStringLiteral("^\\s*(?:[-*+]|\\d+[.)])\\s"));
    static const QRegularExpression emptyItemRe(QStringLiteral("^\\s*[-*+](?:\\s+\\[ \\])?\\s*$"));
    static const QRegularExpression headingRe(QStringLiteral("^ {0,3}(#{1,6}\\s|=+\\s*$)"));
    QStringList lines = note.split(QLatin1Char('\n'));
    int from = 0, to = int(lines.size());
    if (!heading.isEmpty()) {
        const QVariantList heads = outline(note);
        int at = -1;
        for (int i = 0; i < heads.size() && at < 0; ++i)
            if (heads[i].toMap().value(QStringLiteral("text")).toString().trimmed().compare(heading, Qt::CaseInsensitive) == 0)
                at = i;
        if (at < 0) {
            while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
                lines.removeLast();
            if (!lines.isEmpty())
                lines << QString();
            lines << QStringLiteral("## ") + heading << QString() << line << QString();
            return lines.join(QLatin1Char('\n'));
        }
        const auto lineOf = [&](int i) {
            return int(note.left(heads[i].toMap().value(QStringLiteral("pos")).toInt()).count(QLatin1Char('\n')));
        };
        from = lineOf(at);
        if (at + 1 < heads.size())
            to = lineOf(at + 1);
    }
    int last = to - 1; // the last line with something on it
    while (last >= from && lines[last].trimmed().isEmpty())
        --last;
    if (last < from) // an empty note
        return line + QLatin1Char('\n');
    if (emptyItemRe.match(lines[last]).hasMatch() && itemRe.match(line).hasMatch()) {
        lines[last] = line; // the empty box a template leaves
    } else {
        const bool wasList = itemRe.match(lines[last]).hasMatch() || lines[last].startsWith(QLatin1Char(' '))
                             || lines[last].startsWith(QLatin1Char('\t'));
        const bool isList = itemRe.match(line).hasMatch();
        const bool together = wasList == isList && !headingRe.match(lines[last]).hasMatch()
                              && (isList || !isMarkedUp(line)) && !lines[last].startsWith(QLatin1String("---"));
        if (!together)
            lines.insert(++last, QString());
        lines.insert(++last, line);
    }
    if (last + 1 == lines.size())
        lines << QString();
    else if (!lines[last + 1].trimmed().isEmpty())
        lines.insert(last + 1, QString());
    return lines.join(QLatin1Char('\n'));
}

QVariantMap NoteStore::capturePreview(const QString &text) const
{
    const QString as = m_settings.value(QStringLiteral("captureAs"), QStringLiteral("task")).toString();
    const QString line = capturedLine(text, as);
    const QVector<Task> tasks = parseTasks(line);
    const DueDate::Found due = tasks.isEmpty() ? DueDate::Found() : DueDate::find(tasks.first().text);
    const QString note = m_settings.value(QStringLiteral("captureNote")).toString().trimmed();
    return {{"text", line}, {"iso", due.valid() ? due.date.toString(Qt::ISODate) : QString()}, {"name", note}};
}

QVariantMap NoteStore::capture(const QString &text, const QString &to)
{
    if (captureElsewhere) {
        const QVariantMap done = captureElsewhere(text, to);
        if (!done.isEmpty())
            return done;
        m_settings.sync();
    }
    const QString as = m_settings.value(QStringLiteral("captureAs"), QStringLiteral("task")).toString();
    QStringList added;
    const QStringList written = text.split(QLatin1Char('\n'));
    for (const QString &l : written)
        if (const QString line = capturedLine(l, as); !line.isEmpty())
            added << line;
    if (added.isEmpty())
        return {{"ok", false}};

    emit aboutToModifyFiles(); // the editor saves what's on screen first
    QString name = to.trimmed();
    if (name.isEmpty())
        name = m_settings.value(QStringLiteral("captureNote")).toString().trimmed();
    QString path;
    if (name.isEmpty()) {
        path = openDailyNote(QDate::currentDate().toString(Qt::ISODate));
        takeNewCursor();
    } else {
        path = resolveWikiLink(name, {});
        if (path.isEmpty())
            path = createNamedNote(name, {});
    }
    if (path.isEmpty())
        return {{"ok", false}};
    bool ok = false;
    QString now = readFile(path, &ok);
    if (!ok) {
        emit errorOccurred(tr("Couldn't read “%1”").arg(baseName(path)));
        return {{"ok", false}};
    }
    const QString heading = to.trimmed().isEmpty() ? m_settings.value(QStringLiteral("captureHeading")).toString().trimmed() : QString();
    for (const QString &line : std::as_const(added))
        now = addCaptured(now, line, heading);
    if (!writeNote(path, now))
        return {{"ok", false}};
    emit noteChangedOnDisk(path);
    saveCreated();
    return {{"ok", true}, {"name", baseName(path)}};
}

QStringList NoteStore::noteSection(const QString &text, const QString &heading, bool *found)
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```+|~~~+)"));
    static const QRegularExpression headingRe(QStringLiteral("^ {0,3}(#{1,6})\\s+(.*?)\\s*#*\\s*$"));
    QStringList body = text.split(QLatin1Char('\n'));
    if (found)
        *found = true;
    // drop front matter
    if (!body.isEmpty() && body.first().trimmed() == QLatin1String("---"))
        for (int j = 1; j < body.size(); ++j)
            if (body[j].trimmed() == QLatin1String("---") || body[j].trimmed() == QLatin1String("...")) {
                body = body.mid(j + 1);
                break;
            }
    // just one section: from its heading to the next heading of the same or a higher level
    if (!heading.isEmpty()) {
        int from = -1, level = 0, to = body.size();
        bool fence = false;
        for (int j = 0; j < body.size(); ++j) {
            if (fenceRe.match(body[j]).hasMatch()) {
                fence = !fence;
                continue;
            }
            const auto hm = fence ? QRegularExpressionMatch() : headingRe.match(body[j]);
            if (!hm.hasMatch())
                continue;
            if (from < 0 && hm.captured(2).compare(heading, Qt::CaseInsensitive) == 0) {
                from = j + 1; // the heading itself goes in the card's title
                level = hm.captured(1).size();
            } else if (from >= 0 && hm.captured(1).size() <= level) {
                to = j;
                break;
            }
        }
        if (from >= 0)
            body = body.mid(from, to - from);
        else if (found)
            *found = false;
    }
    while (!body.isEmpty() && body.first().trimmed().isEmpty())
        body.removeFirst();
    while (!body.isEmpty() && body.last().trimmed().isEmpty())
        body.removeLast();
    return body;
}

QVariantMap NoteStore::linkPreview(const QString &link, const QString &fromPath) const
{
    QString path, heading;
    if (link.startsWith(QLatin1String("wiki:"))) {
        const QString full = QUrl::fromPercentEncoding(link.mid(5).toUtf8());
        const QString target = full.section(QLatin1Char('#'), 0, 0).trimmed();
        heading = full.section(QLatin1Char('#'), 1).trimmed();
        path = target.isEmpty() ? fromPath : resolveWikiLink(target, fromPath); // [[#Heading]]: this note
    } else {
        static const QRegularExpression schemeRe(QStringLiteral("^[a-zA-Z][a-zA-Z0-9+.-]*:"));
        if (link.isEmpty() || schemeRe.match(link).hasMatch())
            return {};
        path = resolveRelative(link, fromPath);
        heading = QUrl::fromPercentEncoding(link.section(QLatin1Char('#'), 1).toUtf8());
    }
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (path.isEmpty() || (suffix != QLatin1String("md") && suffix != QLatin1String("markdown")))
        return {};
    QString text;
    const auto it = m_notes.constFind(path);
    if (it != m_notes.constEnd()) {
        text = it->text;
    } else {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            return {};
        text = QString::fromUtf8(f.readAll());
    }
    bool found = true;
    QStringList body = noteSection(text, heading, &found);
    const QString name = QFileInfo(path).completeBaseName();
    // the card already has the name at the top
    if (!body.isEmpty() && body.first().startsWith(QLatin1String("# "))
        && body.first().mid(2).trimmed().compare(name, Qt::CaseInsensitive) == 0) {
        body.removeFirst();
        while (!body.isEmpty() && body.first().trimmed().isEmpty())
            body.removeFirst();
    }
    // plenty for a preview, and quick to lay out however long the note is
    constexpr int maxLines = 150;
    const bool more = body.size() > maxLines;
    if (more)
        body = body.mid(0, maxLines);
    return {{"path", path}, {"title", heading.isEmpty() || !found ? name : name + QStringLiteral(" › ") + heading},
            {"folder", insideRoot(path) ? relativeFolder(path) : folderLabel(path)},
            {"text", body.join(QLatin1Char('\n'))}, {"more", more}};
}

QString NoteStore::linkAt(const QString &text, int pos) const
{
    static const QRegularExpression wikiRe(QStringLiteral("!?\\[\\[([^\\[\\]|\\n]+?)(?:\\|[^\\]\\n]*)?\\]\\]"));
    static const QRegularExpression linkRe(QStringLiteral("!?\\[[^\\]\\n]*\\]\\(([^)\\s]+)[^)]*\\)"));
    static const QRegularExpression urlRe(QStringLiteral("https?://[^\\s<>()]+"));
    if (pos < 0 || pos > text.size())
        return {};
    const int ls = text.lastIndexOf(QLatin1Char('\n'), pos - 1) + 1;
    int le = text.indexOf(QLatin1Char('\n'), pos);
    if (le < 0)
        le = text.size();
    const QString line = text.mid(ls, le - ls);
    const int p = pos - ls;

    for (auto it = wikiRe.globalMatch(line); it.hasNext();) {
        const auto m = it.next();
        if (p >= m.capturedStart() && p <= m.capturedEnd())
            return QStringLiteral("wiki:") + QString::fromUtf8(QUrl::toPercentEncoding(m.captured(1)));
    }
    for (auto it = linkRe.globalMatch(line); it.hasNext();) {
        const auto m = it.next();
        if (p >= m.capturedStart() && p <= m.capturedEnd())
            return m.captured(1);
    }
    for (auto it = urlRe.globalMatch(line); it.hasNext();) {
        const auto m = it.next();
        if (p >= m.capturedStart() && p <= m.capturedEnd())
            return m.captured(0);
    }
    return {};
}

// ---------------------------------------------------------------- index

QStringList NoteStore::parseLinks(const QString &text)
{
    static const QRegularExpression codeRe(QStringLiteral("(`+).+?\\1"));
    static const QRegularExpression wikiRe(QStringLiteral("!?\\[\\[([^\\[\\]|#\\n]*)(?:#[^\\[\\]|\\n]*)?(?:\\|[^\\]\\n]*)?\\]\\]"));
    static const QRegularExpression mdRe(QStringLiteral("(?<!!)\\[[^\\]\\n]*\\]\\(([^)\\s]+\\.md)(?:#[^)\\s]*)?\\)"));
    QStringList out;
    if (!text.contains(QLatin1Char('[')))
        return out;
    bool inFence = false;
    const auto lines = QStringView(text).split(QLatin1Char('\n'));
    for (const QStringView v : lines) {
        if (isFence(v)) {
            inFence = !inFence;
            continue;
        }
        if (inFence || (!v.contains(QLatin1String("[[")) && !v.contains(QLatin1String("]("))))
            continue;
        QString line = v.toString();
        if (line.contains(QLatin1Char('`')))
            line.replace(codeRe, QString());
        for (auto it = wikiRe.globalMatch(line); it.hasNext();) {
            const QString t = it.next().captured(1).trimmed();
            if (t.isEmpty())
                continue;
            // embeds of images/PDFs etc. aren't note links
            const QString suffix = QFileInfo(t).suffix().toLower();
            if (!suffix.isEmpty() && suffix != QLatin1String("md") && suffix.size() <= 4
                && !suffix.contains(QLatin1Char(' ')))
                continue;
            out << t;
        }
        for (auto it = mdRe.globalMatch(line); it.hasNext();) {
            const QString t = it.next().captured(1);
            if (!t.contains(QLatin1String("://")))
                out << QStringLiteral("md:") + t;
        }
    }
    out.removeDuplicates();
    return out;
}

void NoteStore::indexFile(const QString &path, qint64 mtime, const QString &text)
{
    NoteInfo info;
    info.path = path;
    info.name = QFileInfo(path).completeBaseName();
    info.mtime = mtime;
    info.text = text;
    info.links = parseLinks(text);
    info.tags = parseTags(text);
    for (const Task &t : parseTasks(text)) {
        ++info.tasksTotal;
        info.tasksDone += t.done ? 1 : 0;
    }
    m_notes.insert(path, info);
}

QString NoteStore::resolveRaw(const QString &raw, const QString &fromPath) const
{
    if (raw.startsWith(QLatin1String("md:"))) {
        const QString p = resolveRelative(raw.mid(3), fromPath);
        return m_notes.contains(p) ? p : QString();
    }
    return resolveWikiLink(raw, fromPath);
}

QString NoteStore::snippetFor(const QString &text, const QString &needle) const
{
    const int i = text.indexOf(needle, 0, Qt::CaseInsensitive);
    if (i < 0)
        return {};
    const int ls = text.lastIndexOf(QLatin1Char('\n'), i) + 1;
    int le = text.indexOf(QLatin1Char('\n'), i);
    if (le < 0)
        le = text.size();
    QString line = text.mid(ls, le - ls);
    int at = i - ls;
    const int lead = line.size() - line.trimmed().size() == 0 ? 0 : line.indexOf(line.trimmed().at(0));
    line = line.mid(lead);
    at -= lead;
    if (line.size() > 110) {
        const int start = qMax(0, at - 40);
        line = (start > 0 ? QStringLiteral("…") : QString()) + line.mid(start, 110)
             + (start + 110 < line.size() ? QStringLiteral("…") : QString());
    }
    return line;
}

QVariantList NoteStore::backlinks(const QString &path) const
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
    QVariantList out;
    for (const NoteInfo &n : m_notes) {
        if (n.path == path)
            continue;
        bool links = false;
        for (const QString &raw : n.links)
            if (resolveRaw(raw, n.path) == path) {
                links = true;
                break;
            }
        if (!links)
            continue;
        QStringList snippets;
        bool inFence = false;
        for (const QString &line : n.text.split(QLatin1Char('\n'))) {
            if (fenceRe.match(line).hasMatch()) {
                inFence = !inFence;
                continue;
            }
            if (inFence || !line.contains(QLatin1Char('[')))
                continue;
            for (const QString &raw : parseLinks(line))
                if (resolveRaw(raw, n.path) == path) {
                    QString t = line.trimmed();
                    if (t.size() > 160)
                        t = t.left(157) + QStringLiteral("…");
                    snippets << t;
                    break;
                }
            if (snippets.size() >= 3)
                break;
        }
        out << QVariantMap{{"path", n.path}, {"name", n.name}, {"folder", relativeFolder(n.path)},
                           {"snippets", snippets}};
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("name").toString().compare(b.toMap().value("name").toString(), Qt::CaseInsensitive) < 0;
    });
    return out;
}

QVariantList NoteStore::outgoingLinks(const QString &path) const
{
    QVariantList out;
    const auto it = m_notes.constFind(path);
    if (it == m_notes.constEnd())
        return out;
    QSet<QString> seen;
    for (const QString &raw : it->links) {
        const QString resolved = resolveRaw(raw, path);
        const QString key = resolved.isEmpty() ? raw.toLower() : resolved;
        if (seen.contains(key) || resolved == path)
            continue;
        seen.insert(key);
        const bool md = raw.startsWith(QLatin1String("md:"));
        const QString name = resolved.isEmpty() ? (md ? QFileInfo(raw.mid(3)).completeBaseName() : raw)
                                                : QFileInfo(resolved).completeBaseName();
        out << QVariantMap{{"name", name}, {"path", resolved}, {"target", md ? raw.mid(3) : raw},
                           {"wiki", !md}, {"folder", resolved.isEmpty() ? QString() : relativeFolder(resolved)}};
    }
    return out;
}

QVariantList NoteStore::unlinkedMentions(const QString &path) const
{
    QVariantList out;
    const QString name = QFileInfo(path).completeBaseName();
    if (name.size() < 3)
        return out;
    const QRegularExpression re(QStringLiteral("(?<![\\w\\[|])") + QRegularExpression::escape(name)
                                    + QStringLiteral("(?![\\w\\]|])"),
                                QRegularExpression::CaseInsensitiveOption);
    for (const NoteInfo &n : m_notes) {
        if (n.path == path)
            continue;
        bool linked = false;
        for (const QString &raw : n.links)
            if (resolveRaw(raw, n.path) == path) {
                linked = true;
                break;
            }
        if (linked)
            continue;
        QStringList snippets;
        for (const QString &line : n.text.split(QLatin1Char('\n'))) {
            if (re.match(line).hasMatch()) {
                QString t = line.trimmed();
                if (t.size() > 160)
                    t = t.left(157) + QStringLiteral("…");
                snippets << t;
                if (snippets.size() >= 2)
                    break;
            }
        }
        if (!snippets.isEmpty())
            out << QVariantMap{{"path", n.path}, {"name", n.name}, {"folder", relativeFolder(n.path)},
                               {"snippets", snippets}};
        if (out.size() >= 50)
            break;
    }
    return out;
}

namespace {

// A line of context around a match, split for highlighting in the view.
QVariantMap contextFor(const QString &text, const Search::Match &m)
{
    const int ls = text.lastIndexOf(QLatin1Char('\n'), m.start - 1) + 1;
    int le = text.indexOf(QLatin1Char('\n'), m.start);
    if (le < 0)
        le = text.size();
    // a match running over line ends shows its first line only
    const int hitEnd = qMin(m.start + m.length, le);
    QString pre = text.mid(ls, m.start - ls);
    QString hit = text.mid(m.start, hitEnd - m.start);
    QString post = text.mid(hitEnd, le - hitEnd);
    // trim leading indentation, keep the context short
    int lead = 0;
    while (lead < pre.size() && pre.at(lead).isSpace())
        ++lead;
    pre = pre.mid(lead);
    if (pre.size() > 48)
        pre = QStringLiteral("…") + pre.right(46);
    if (post.size() > 90)
        post = post.left(88) + QStringLiteral("…");
    if (hit.size() > 120)
        hit = hit.left(118) + QStringLiteral("…");
    return {{"pre", pre}, {"hit", hit}, {"post", post}};
}

} // namespace

QVariantMap NoteStore::searchAll(const QString &query, const QVariantMap &options, const QVariant &replace) const
{
    const Search::Options opts = Search::Options::fromMap(options);
    const Search::Query q = Search::parse(query, opts);
    QVariantMap result;
    if (!q.error.isEmpty()) {
        result.insert(QStringLiteral("error"), q.error);
        return result;
    }
    if (q.isEmpty())
        return result;
    const bool replacing = replace.isValid() && !replace.isNull();
    const QString rep = replace.toString();

    struct NoteHits { const NoteInfo *n; QVector<Search::Match> hits; };
    QVector<NoteHits> found;
    int total = 0;
    const int maxTotal = 5000;
    for (const NoteInfo &n : m_notes) {
        if (!Search::passesFilters(q, n.name, relativeFolder(n.path), n.tags))
            continue;
        NoteHits nh{&n, {}};
        if (q.hasText()) {
            nh.hits = Search::findAll(n.text, q, replacing ? &rep : nullptr, maxTotal - total + 1);
            if (nh.hits.isEmpty())
                continue;
        }
        total += nh.hits.size();
        found << nh;
        if (total > maxTotal)
            break;
    }
    // most matches first, then by name
    std::sort(found.begin(), found.end(), [](const NoteHits &a, const NoteHits &b) {
        if (a.hits.size() != b.hits.size())
            return a.hits.size() > b.hits.size();
        return a.n->name.compare(b.n->name, Qt::CaseInsensitive) < 0;
    });

    QVariantList notes;
    for (const NoteHits &nh : std::as_const(found)) {
        QVariantList matches;
        int line = 1, scanned = 0;
        for (const Search::Match &m : nh.hits) {
            line += int(QStringView(nh.n->text).mid(scanned, m.start - scanned).count(QLatin1Char('\n')));
            scanned = m.start;
            if (matches.size() >= 200)
                break; // the count still says how many there are
            QVariantMap mm = contextFor(nh.n->text, m);
            mm.insert(QStringLiteral("start"), m.start);
            mm.insert(QStringLiteral("length"), m.length);
            mm.insert(QStringLiteral("line"), line);
            if (replacing)
                mm.insert(QStringLiteral("replacement"), m.replacement);
            matches << mm;
        }
        notes << QVariantMap{{"path", nh.n->path}, {"name", nh.n->name}, {"folder", relativeFolder(nh.n->path)},
                             {"count", nh.hits.size()}, {"matches", matches}};
    }
    result.insert(QStringLiteral("notes"), notes);
    result.insert(QStringLiteral("total"), qMin(total, maxTotal));
    result.insert(QStringLiteral("truncated"), total > maxTotal);
    result.insert(QStringLiteral("hasText"), q.hasText());
    return result;
}

QVariantMap NoteStore::matchText(const QString &text, const QString &query, const QVariantMap &options,
                                 const QVariant &replace) const
{
    const Search::Query q = Search::parse(query, Search::Options::fromMap(options), false);
    if (!q.error.isEmpty())
        return {{"error", q.error}, {"hits", QVariantList()}};
    const bool replacing = replace.isValid() && !replace.isNull();
    const QString rep = replace.toString();
    QVariantList hits;
    for (const Search::Match &m : Search::findAll(text, q, replacing ? &rep : nullptr, 20000))
        hits << QVariantMap{{"start", m.start}, {"length", m.length}, {"replacement", m.replacement}};
    return {{"hits", hits}};
}

QVariantMap NoteStore::replaceInNotes(const QString &query, const QVariantMap &options,
                                      const QString &replacement, const QStringList &paths)
{
    const Search::Query q = Search::parse(query, Search::Options::fromMap(options));
    if (!q.error.isEmpty() || !q.hasText())
        return {{"error", q.error.isEmpty() ? tr("Nothing to replace") : q.error}};
    emit aboutToModifyFiles(); // lets the editor save first
    QHash<QString, ReplaceBackup> backup;
    int notes = 0, replaced = 0;
    QStringList changed;
    const auto snapshot = m_notes; // writeNote updates m_notes as it goes
    for (const NoteInfo &n : snapshot) {
        if (!paths.isEmpty() && !paths.contains(n.path))
            continue;
        if (!Search::passesFilters(q, n.name, relativeFolder(n.path), n.tags))
            continue;
        const QVector<Search::Match> hits = Search::findAll(n.text, q, &replacement);
        if (hits.isEmpty())
            continue;
        const QString after = Search::applyReplacements(n.text, hits);
        if (after == n.text)
            continue;
        m_history.snapshot(n.path, n.text, QStringLiteral("replace"), true);
        if (!writeNote(n.path, after))
            continue;
        backup.insert(n.path, {n.text, after});
        changed << n.path;
        ++notes;
        replaced += hits.size();
    }
    if (!backup.isEmpty())
        m_replaceBackup = backup;
    for (const QString &p : std::as_const(changed))
        emit noteChangedOnDisk(p);
    return {{"notes", notes}, {"replaced", replaced}};
}

bool NoteStore::restoreVersion(const QString &path, const QString &id)
{
    const QString old = m_history.versionText(id);
    if (old.isNull() || !QFileInfo::exists(path))
        return false;
    emit aboutToModifyFiles(); // the editor saves what's on screen first
    bool ok = false;
    const QString now = readFile(path, &ok);
    if (ok && now == old)
        return true;
    if (ok)
        m_history.snapshot(path, now, QStringLiteral("restore"), true);
    if (!writeNote(path, old))
        return false;
    emit noteChangedOnDisk(path);
    return true;
}

QVariantMap NoteStore::textStats(const QString &text) const
{
    QStringView body(text);
    if (body.startsWith(QLatin1String("---\n")) || body.startsWith(QLatin1String("---\r\n"))) {
        const int end = int(body.indexOf(QLatin1String("\n---"), 3));
        if (end > 0) {
            const int nl = int(body.indexOf(QLatin1Char('\n'), end + 4));
            body = nl < 0 ? QStringView() : body.mid(nl + 1);
        }
    }
    int words = 0, noSpaces = 0;
    bool inWord = false, wordHasText = false;
    for (const QChar c : body) {
        if (c.isSpace()) {
            if (inWord && wordHasText)
                ++words;
            inWord = wordHasText = false;
            continue;
        }
        ++noSpaces;
        inWord = true;
        if (c.isLetterOrNumber())
            wordHasText = true;
    }
    if (inWord && wordHasText)
        ++words;
    return {{"words", words}, {"chars", int(body.size())}, {"charsNoSpaces", noSpaces},
            {"minutes", words / 230.0}};
}

void NoteStore::copyText(const QString &text) const
{
    QGuiApplication::clipboard()->setText(text);
}

QVariantMap NoteStore::undoReplace()
{
    emit aboutToModifyFiles();
    int restored = 0, skipped = 0;
    QStringList changed;
    for (auto it = m_replaceBackup.cbegin(); it != m_replaceBackup.cend(); ++it) {
        bool ok = false;
        const QString now = readFile(it.key(), &ok);
        // edited since the replace: leave it rather than lose those edits
        if (!ok || now != it->after) {
            ++skipped;
            continue;
        }
        if (writeNote(it.key(), it->before)) {
            ++restored;
            changed << it.key();
        }
    }
    m_replaceBackup.clear();
    for (const QString &p : std::as_const(changed))
        emit noteChangedOnDisk(p);
    return {{"restored", restored}, {"skipped", skipped}};
}

QVariantList NoteStore::searchNotes(const QString &query, int limit) const
{
    struct Hit { int score; const NoteInfo *n; };
    const QString q = query.trimmed().toLower();
    QVector<Hit> hits;
    for (const NoteInfo &n : m_notes) {
        const QString name = n.name.toLower();
        const QString rel = relativeFolder(n.path).toLower();
        int score = -1;
        if (q.isEmpty())
            score = 0;
        else if (name == q)
            score = 1000;
        else if (name.startsWith(q))
            score = 800 - name.size();
        else if (name.contains(QLatin1Char(' ') + q) || name.contains(QLatin1Char('-') + q))
            score = 600 - name.size();
        else if (name.contains(q))
            score = 500 - name.size();
        else if ((rel + QLatin1Char('/') + name).contains(q))
            score = 300;
        else {
            // subsequence match
            int qi = 0, gaps = 0, last = -1;
            for (int i = 0; i < name.size() && qi < q.size(); ++i)
                if (name[i] == q[qi]) {
                    if (last >= 0)
                        gaps += i - last - 1;
                    last = i;
                    ++qi;
                }
            if (qi == q.size())
                score = qMax(1, 200 - gaps * 5 - name.size());
        }
        if (score >= 0)
            hits.append({score, &n});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        if (a.score != b.score)
            return a.score > b.score;
        return a.n->name.compare(b.n->name, Qt::CaseInsensitive) < 0;
    });
    QVariantList out;
    for (const Hit &h : std::as_const(hits)) {
        out << QVariantMap{{"path", h.n->path}, {"name", h.n->name}, {"folder", relativeFolder(h.n->path)}};
        if (out.size() >= limit)
            break;
    }
    return out;
}

QVariantList NoteStore::recentNotes() const
{
    QVariantList out;
    const QStringList rel = m_settings.value(QStringLiteral("recent")).toStringList();
    for (const QString &r : rel) {
        const QString p = m_root + QLatin1Char('/') + r;
        if (m_notes.contains(p))
            out << QVariantMap{{"path", p}, {"name", QFileInfo(p).completeBaseName()}, {"folder", relativeFolder(p)}};
    }
    return out;
}

void NoteStore::addRecent(const QString &path)
{
    if (!insideRoot(path) || path == m_root)
        return;
    QStringList rel = m_settings.value(QStringLiteral("recent")).toStringList();
    const QString r = path.mid(m_root.size() + 1);
    rel.removeAll(r);
    rel.prepend(r);
    while (rel.size() > 30)
        rel.removeLast();
    m_settings.setValue(QStringLiteral("recent"), rel);
}

QString NoteStore::linkTextFor(const QString &path, const QString &fromPath) const
{
    // shortest unambiguous name for [[...]]
    const QString name = QFileInfo(path).completeBaseName();
    if (resolveWikiLink(name, fromPath) == path)
        return name;
    return path.mid(m_root.size() + 1).chopped(QFileInfo(path).suffix().size() + 1);
}

// Rewrites links in all notes after files move (old path -> new path; a moved
// folder is in the map too). Runs before the move, while disk and index still
// have the old paths. Handles [[wiki links]] that name a path or a renamed
// note, and relative Markdown links and images, including the ones inside the
// moved notes themselves. Returns how many notes changed.
int NoteStore::updateLinksForMoves(const QHash<QString, QString> &moves)
{
    auto mapPath = [&moves](const QString &p) {
        const auto it = moves.constFind(p);
        if (it != moves.constEnd())
            return it.value();
        for (auto m = moves.cbegin(); m != moves.cend(); ++m)
            if (p.startsWith(m.key() + QLatin1Char('/')))
                return m.value() + p.mid(m.key().size());
        return p;
    };
    auto relNoExt = [this](const QString &p) {
        return p.mid(m_root.size() + 1).chopped(QFileInfo(p).suffix().size() + 1);
    };
    static const QRegularExpression wikiRe(
        QStringLiteral("(!?\\[\\[)([^\\[\\]|#\\n]*)((?:#[^\\[\\]|\\n]*)?(?:\\|[^\\]\\n]*)?\\]\\])"));
    static const QRegularExpression mdRe(
        QStringLiteral("(!?\\[[^\\]\\n]*\\]\\()(<[^>\\n]+>|[^)\\s]+)((?:\\s+\"[^\"\\n]*\")?\\))"));

    int changedFiles = 0;
    const QList<NoteInfo> notes = m_notes.values();
    for (const NoteInfo &n : notes) {
        const QString from = n.path;
        const QString newFrom = mapPath(from);
        QString text = n.text;
        bool changed = false;

        // [[wiki links]]
        {
            QString out;
            int last = 0;
            for (auto it = wikiRe.globalMatch(text); it.hasNext();) {
                const auto m = it.next();
                const QString t = m.captured(2).trimmed();
                if (t.isEmpty())
                    continue;
                const QString old = resolveWikiLink(t, from);
                const QString now = old.isEmpty() ? old : mapPath(old);
                if (old.isEmpty() || now == old)
                    continue;
                // a path stays a path; a bare name only changes if the name did
                QString replacement;
                if (t.contains(QLatin1Char('/')))
                    replacement = relNoExt(now);
                else if (QFileInfo(now).completeBaseName() != QFileInfo(old).completeBaseName())
                    replacement = QFileInfo(now).completeBaseName();
                else
                    continue;
                out += text.mid(last, m.capturedStart(2) - last) + replacement;
                last = m.capturedEnd(2);
                changed = true;
            }
            if (last > 0)
                text = out + text.mid(last);
        }

        // [text](relative/link.md) and ![](images/a.png)
        {
            QString out;
            int last = 0;
            for (auto it = mdRe.globalMatch(text); it.hasNext();) {
                const auto m = it.next();
                QString dest = m.captured(2);
                const bool angle = dest.startsWith(QLatin1Char('<'));
                if (angle)
                    dest = dest.mid(1, dest.size() - 2);
                if (dest.isEmpty() || dest.startsWith(QLatin1Char('#')) || dest.startsWith(QLatin1Char('/'))
                    || dest.contains(QLatin1String("://")) || dest.startsWith(QLatin1String("mailto:")))
                    continue;
                const QString old = resolveRelative(dest, from);
                if (old.isEmpty() || !QFileInfo::exists(old))
                    continue;
                const QString now = mapPath(old);
                if (now == old && newFrom == from)
                    continue;
                QString rel = QDir(QFileInfo(newFrom).absolutePath()).relativeFilePath(now);
                const int hash = dest.indexOf(QLatin1Char('#'));
                if (hash >= 0)
                    rel += dest.mid(hash);
                QString written;
                if (angle)
                    written = QLatin1Char('<') + rel + QLatin1Char('>');
                else
                    written = QString(rel).replace(QLatin1Char(' '), QLatin1String("%20"));
                if (written == m.captured(2))
                    continue;
                out += text.mid(last, m.capturedStart(2) - last) + written;
                last = m.capturedEnd(2);
                changed = true;
            }
            if (last > 0)
                text = out + text.mid(last);
        }

        if (!changed)
            continue;
        m_history.snapshot(from, n.text, QStringLiteral("links"), true);
        QSaveFile f(from);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(text.toUtf8());
            if (f.commit()) {
                ++changedFiles;
                m_notes[from].text = text; // the open note reloads: lastKnown differs
            }
        }
    }
    return changedFiles;
}

// ---------------------------------------------------------------- tags

QStringList NoteStore::parseTags(const QString &text)
{
    static const QRegularExpression codeRe(QStringLiteral("(`+).+?\\1"));
    static const QRegularExpression tagRe(QStringLiteral("(?<![\\w#&/(\\]])#([\\p{L}_][\\p{L}\\p{N}_/-]*)"));
    static const QRegularExpression fmInline(QStringLiteral("^tags?\\s*:\\s*(.*)$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression fmItem(QStringLiteral("^\\s*-\\s*(.+)$"));

    QStringList out;
    auto add = [&out](QString t) {
        t = t.trimmed();
        while (t.startsWith(QLatin1Char('#')))
            t.remove(0, 1);
        t.remove(QLatin1Char('"'));
        t.remove(QLatin1Char('\''));
        while (t.endsWith(QLatin1Char('/')))
            t.chop(1);
        if (t.isEmpty() || t.contains(QLatin1Char(' ')))
            return;
        for (const QString &e : std::as_const(out))
            if (e.compare(t, Qt::CaseInsensitive) == 0)
                return;
        out << t;
    };

    const QStringList lines = text.split(QLatin1Char('\n'));
    int i = 0;
    // YAML front matter: tags: [a, b] / tags: a, b / tags:\n  - a
    if (!lines.isEmpty() && lines.first().trimmed() == QLatin1String("---")) {
        int end = -1;
        for (int j = 1; j < lines.size(); ++j)
            if (lines[j].trimmed() == QLatin1String("---") || lines[j].trimmed() == QLatin1String("...")) {
                end = j;
                break;
            }
        if (end > 0) {
            for (int j = 1; j < end; ++j) {
                const auto m = fmInline.match(lines[j]);
                if (!m.hasMatch())
                    continue;
                QString v = m.captured(1).trimmed();
                if (v.startsWith(QLatin1Char('[')))
                    v = v.mid(1, v.lastIndexOf(QLatin1Char(']')) - 1);
                if (!v.isEmpty()) {
                    for (const QString &t : v.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts))
                        add(t);
                } else {
                    for (int k = j + 1; k < end; ++k) {
                        const auto im = fmItem.match(lines[k]);
                        if (!im.hasMatch())
                            break;
                        add(im.captured(1));
                    }
                }
            }
            i = end + 1;
        }
    }

    bool inFence = false;
    for (; i < lines.size(); ++i) {
        if (isFence(lines[i])) {
            inFence = !inFence;
            continue;
        }
        if (inFence || !lines[i].contains(QLatin1Char('#')))
            continue;
        QString line = lines[i];
        if (line.contains(QLatin1Char('`')))
            line.replace(codeRe, QString());
        for (auto it = tagRe.globalMatch(line); it.hasNext();)
            add(it.next().captured(1));
    }
    return out;
}

QVariantList NoteStore::allTags() const
{
    // counts per tag including implied parents (a/b counts toward a)
    QMap<QString, QPair<QString, QSet<QString>>> tags; // lower -> (display, notes)
    for (const NoteInfo &n : m_notes) {
        for (const QString &t : n.tags) {
            const QStringList parts = t.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            QString acc;
            for (const QString &part : parts) {
                acc = acc.isEmpty() ? part : acc + QLatin1Char('/') + part;
                auto &e = tags[acc.toLower()];
                if (e.first.isEmpty())
                    e.first = acc;
                e.second.insert(n.path);
            }
        }
    }
    QVariantList out;
    for (auto it = tags.constBegin(); it != tags.constEnd(); ++it) {
        const QString display = it.value().first;
        const int depth = display.count(QLatin1Char('/'));
        const QString key = it.key();
        bool hasChildren = false;
        auto next = std::next(it);
        if (next != tags.constEnd() && next.key().startsWith(key + QLatin1Char('/')))
            hasChildren = true;
        out << QVariantMap{{"tag", display}, {"name", display.section(QLatin1Char('/'), -1)},
                           {"depth", depth}, {"count", it.value().second.size()}, {"hasChildren", hasChildren}};
    }
    return out;
}

QStringList NoteStore::tagsOf(const QString &path) const
{
    const auto it = m_notes.constFind(path);
    return it == m_notes.constEnd() ? QStringList() : it->tags;
}

QString NoteStore::tagAt(const QString &text, int pos) const
{
    static const QRegularExpression tagRe(QStringLiteral("(?<![\\w#&/(\\]])#([\\p{L}_][\\p{L}\\p{N}_/-]*)"));
    if (pos < 0 || pos > text.size())
        return {};
    const int ls = text.lastIndexOf(QLatin1Char('\n'), pos - 1) + 1;
    int le = text.indexOf(QLatin1Char('\n'), pos);
    if (le < 0)
        le = text.size();
    const QString line = text.mid(ls, le - ls);
    for (auto it = tagRe.globalMatch(line); it.hasNext();) {
        const auto m = it.next();
        if (pos - ls >= m.capturedStart() && pos - ls <= m.capturedEnd())
            return m.captured(1);
    }
    return {};
}

// ---------------------------------------------------------------- pins

QVariantList NoteStore::pinned() const
{
    QVariantList out;
    for (const QString &r : m_settings.value(QStringLiteral("pinned")).toStringList()) {
        const QString p = m_root + QLatin1Char('/') + r;
        if (QFileInfo(p).isFile())
            out << QVariantMap{{"path", p}, {"name", QFileInfo(p).completeBaseName()}, {"folder", relativeFolder(p)}};
    }
    return out;
}

bool NoteStore::isPinned(const QString &path) const
{
    if (!insideRoot(path))
        return false;
    return m_settings.value(QStringLiteral("pinned")).toStringList().contains(path.mid(m_root.size() + 1));
}

void NoteStore::togglePin(const QString &path)
{
    if (!insideRoot(path) || path == m_root)
        return;
    QStringList list = m_settings.value(QStringLiteral("pinned")).toStringList();
    const QString r = path.mid(m_root.size() + 1);
    if (list.contains(r))
        list.removeAll(r);
    else
        list << r;
    m_settings.setValue(QStringLiteral("pinned"), list);
    emit pinnedChanged();
}

void NoteStore::movePinned(const QString &oldPath, const QString &newPath)
{
    QStringList list = m_settings.value(QStringLiteral("pinned")).toStringList();
    const QString o = oldPath.mid(m_root.size() + 1), n = newPath.mid(m_root.size() + 1);
    bool changed = false;
    for (QString &r : list) {
        if (r == o) {
            r = n;
            changed = true;
        } else if (r.startsWith(o + QLatin1Char('/'))) {
            r = n + r.mid(o.size());
            changed = true;
        }
    }
    if (changed) {
        m_settings.setValue(QStringLiteral("pinned"), list);
        emit pinnedChanged();
    }
}

void NoteStore::removePinned(const QString &path)
{
    QStringList list = m_settings.value(QStringLiteral("pinned")).toStringList();
    const QString r = path.mid(m_root.size() + 1);
    const int before = list.size();
    list.erase(std::remove_if(list.begin(), list.end(), [&](const QString &e) {
        return e == r || e.startsWith(r + QLatin1Char('/'));
    }), list.end());
    if (list.size() != before) {
        m_settings.setValue(QStringLiteral("pinned"), list);
        emit pinnedChanged();
    }
}

// ---------------------------------------------------------------- outline

QVariantList NoteStore::outline(const QString &text)
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
    static const QRegularExpression atxRe(QStringLiteral("^ {0,3}(#{1,6})\\s+(.*?)\\s*#*\\s*$"));
    static const QRegularExpression setext1(QStringLiteral("^ {0,3}=+\\s*$"));
    static const QRegularExpression setext2(QStringLiteral("^ {0,3}-+\\s*$"));
    static const QRegularExpression listOrQuote(QStringLiteral("^\\s*([-*+>]|\\d+[.)])\\s"));

    QVariantList out;
    const QStringList lines = text.split(QLatin1Char('\n'));
    QVector<int> starts(lines.size());
    int pos = 0;
    for (int i = 0; i < lines.size(); ++i) {
        starts[i] = pos;
        pos += lines[i].size() + 1;
    }
    int i = 0;
    if (!lines.isEmpty() && lines.first().trimmed() == QLatin1String("---")) {
        for (int j = 1; j < lines.size(); ++j)
            if (lines[j].trimmed() == QLatin1String("---") || lines[j].trimmed() == QLatin1String("...")) {
                i = j + 1;
                break;
            }
    }
    bool inFence = false;
    for (; i < lines.size(); ++i) {
        const QString &line = lines[i];
        if (fenceRe.match(line).hasMatch()) {
            inFence = !inFence;
            continue;
        }
        if (inFence)
            continue;
        if (const auto m = atxRe.match(line); m.hasMatch()) {
            out << QVariantMap{{"level", m.capturedLength(1)}, {"text", m.captured(2)}, {"pos", starts[i]}};
            continue;
        }
        // setext: a paragraph line underlined with === or ---
        if (i + 1 < lines.size() && !line.trimmed().isEmpty() && !listOrQuote.match(line).hasMatch()
            && (i == 0 || lines[i - 1].trimmed().isEmpty())) {
            if (setext1.match(lines[i + 1]).hasMatch())
                out << QVariantMap{{"level", 1}, {"text", line.trimmed()}, {"pos", starts[i]}};
            else if (setext2.match(lines[i + 1]).hasMatch())
                out << QVariantMap{{"level", 2}, {"text", line.trimmed()}, {"pos", starts[i]}};
            else
                continue;
            ++i;
        }
    }
    // checklist progress: each task counts for its heading and that heading's parents
    const QVector<Task> tasks = parseTasks(text);
    if (tasks.isEmpty())
        return out;
    QVector<int> done(out.size(), 0), total(out.size(), 0), levels, positions;
    for (const QVariant &v : std::as_const(out)) {
        levels << v.toMap().value(QStringLiteral("level")).toInt();
        positions << v.toMap().value(QStringLiteral("pos")).toInt();
    }
    int h = -1;
    for (const Task &t : tasks) {
        while (h + 1 < positions.size() && positions[h + 1] < t.markPos)
            ++h;
        int level = 7;
        for (int j = h; j >= 0; --j)
            if (levels[j] < level) {
                level = levels[j];
                ++total[j];
                done[j] += t.done ? 1 : 0;
            }
    }
    for (int j = 0; j < out.size(); ++j) {
        QVariantMap m = out[j].toMap();
        m.insert(QStringLiteral("done"), done[j]);
        m.insert(QStringLiteral("total"), total[j]);
        out[j] = m;
    }
    return out;
}

// ---------------------------------------------------------------- templates

QString NoteStore::templateFolder() const
{
    const QString f = m_settings.value(QStringLiteral("templateFolder")).toString();
    return QDir::cleanPath(m_root + QLatin1Char('/') + (f.isEmpty() ? QStringLiteral("Templates") : f));
}

bool NoteStore::inTemplates(const QString &path) const
{
    const QString dir = templateFolder();
    return dir != m_root && (path == dir || path.startsWith(dir + QLatin1Char('/')));
}

QVariantList NoteStore::templates() const
{
    QVariantList out;
    const QString dir = templateFolder();
    for (const NoteInfo &n : m_notes) {
        if (!inTemplates(n.path))
            continue;
        QString preview;
        static const QRegularExpression frontRe(QStringLiteral("\\A---\\n.*?\\n---(?:\\n|\\z)"),
                                                QRegularExpression::DotMatchesEverythingOption);
        static const QRegularExpression marksRe(
            QStringLiteral("^\\s*(?:#{1,6}\\s+|[-*+]\\s+(?:\\[.\\]\\s*)?|>\\s*)|\\{\\{\\s*cursor\\s*\\}\\}"),
            QRegularExpression::CaseInsensitiveOption);
        QString body = n.text;
        body.remove(frontRe);
        const QStringList lines = body.split(QLatin1Char('\n'));
        for (QString l : lines) {
            const QString p = plainText(l.remove(marksRe)).trimmed();
            if (p.isEmpty())
                continue;
            preview += (preview.isEmpty() ? QString() : QStringLiteral("  ·  ")) + p;
            if (preview.size() > 90)
                break;
        }
        const QString sub = QFileInfo(n.path).absolutePath().mid(dir.size() + 1);
        out << QVariantMap{{"path", n.path}, {"name", sub.isEmpty() ? n.name : sub + QLatin1Char('/') + n.name},
                           {"relative", n.path.mid(m_root.size() + 1)}, {"preview", preview}};
    }
    QCollator col;
    col.setNumericMode(true);
    col.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(out.begin(), out.end(), [&col](const QVariant &a, const QVariant &b) {
        return col.compare(a.toMap().value(QStringLiteral("name")).toString(),
                           b.toMap().value(QStringLiteral("name")).toString()) < 0;
    });
    return out;
}

QVariantMap NoteStore::fillTemplate(const QString &templatePath, const QString &notePath) const
{
    const QString name = QFileInfo(notePath).completeBaseName();
    QDateTime when = QDateTime::currentDateTime();
    if (isDailyNote(notePath)) // a daily note's date is its own
        when.setDate(QDate::fromString(name, Qt::ISODate));
    QFile f(templatePath);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const Templates::Filled filled = Templates::fill(QString::fromUtf8(f.readAll()), name, when);
    return {{"text", filled.text}, {"cursor", filled.cursor}};
}

QString NoteStore::fileNameFor(const QString &title)
{
    QString n = title.simplified();
    n.replace(QLatin1Char('/'), QLatin1Char(' '));
    while (n.startsWith(QLatin1Char('.')))
        n.remove(0, 1);
    return n.trimmed();
}

bool NoteStore::writeNew(const QString &path, const QString &text, int cursor)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit()) {
        emit errorOccurred(tr("Couldn't create “%1”").arg(QFileInfo(path).completeBaseName()));
        return false;
    }
    m_lastKnown.insert(path, text);
    setCreated(path, QDateTime::currentMSecsSinceEpoch());
    m_newCursor = cursor;
    expandTo(path);
    rebuild();
    return true;
}

int NoteStore::takeNewCursor()
{
    const int c = m_newCursor;
    m_newCursor = -1;
    return c;
}

QString NoteStore::createFromTemplate(const QString &templatePath, const QString &title, const QString &where)
{
    if (!QFileInfo(templatePath).isFile()) {
        emit errorOccurred(tr("That template is gone"));
        return {};
    }
    QString dir = dirFor(where);
    if (inTemplates(dir)) // a note made from a template isn't one
        dir = m_root;
    const QString name = fileNameFor(title);
    const QString path = uniquePath(dir, name.isEmpty() ? tr("Untitled") : name, QStringLiteral(".md"));
    const QVariantMap filled = fillTemplate(templatePath, path);
    return writeNew(path, filled.value(QStringLiteral("text")).toString(),
                    filled.value(QStringLiteral("cursor")).toInt()) ? path : QString();
}

QString NoteStore::quickNote(const QString &title, const QString &templateName)
{
    const QString name = fileNameFor(title);
    if (!name.isEmpty()) {
        const QString there = m_root + QLatin1Char('/') + name + QStringLiteral(".md");
        if (QFileInfo(there).isFile())
            return there;
    }
    if (!templateName.isEmpty()) {
        const QVariantList all = templates();
        for (const QVariant &t : all)
            if (t.toMap().value(QStringLiteral("name")).toString().compare(templateName, Qt::CaseInsensitive) == 0)
                return createFromTemplate(t.toMap().value(QStringLiteral("path")).toString(), title, {});
        emit errorOccurred(tr("There's no template called “%1”").arg(templateName));
    }
    const QString path = name.isEmpty() ? uniquePath(m_root, tr("Untitled"), QStringLiteral(".md"))
                                        : m_root + QLatin1Char('/') + name + QStringLiteral(".md");
    return writeNew(path, QString(), 0) ? path : QString();
}

QString NoteStore::saveAsTemplate(const QString &name, const QString &text)
{
    const QString path = uniquePath(templateFolder(), name, QStringLiteral(".md"));
    const bool ok = writeNew(path, text, -1);
    return ok ? path : QString();
}

bool NoteStore::addExampleTemplates()
{
    const QVector<QPair<QString, QString>> examples{
        {tr("Daily note"), tr("# {{date:dddd d MMMM yyyy}}\n\n[[{{yesterday}}]] · [[{{tomorrow}}]]\n\n"
                              "## To do\n\n- [ ] {{cursor}}\n\n## Notes\n\n")},
        {tr("Meeting"), tr("# {{title}}\n\n**When:** {{date}} {{time}}\n**Who:** {{cursor}}\n\n"
                           "## Notes\n\n## To do\n\n- [ ] \n")},
        {tr("Project"), tr("---\ntags: [project]\n---\n# {{title}}\n\nStarted {{date}}\n\n"
                           "## Goal\n\n{{cursor}}\n\n## Tasks\n\n- [ ] \n\n## Links\n\n")}};
    bool ok = true;
    for (const auto &e : examples) {
        const QString path = templateFolder() + QLatin1Char('/') + e.first + QStringLiteral(".md");
        if (!QFileInfo::exists(path))
            ok = writeNew(path, e.second, -1) && ok;
    }
    return ok;
}

void NoteStore::moveTemplateSettings(const QString &source, const QString &target)
{
    if (!insideRoot(source) || !insideRoot(target))
        return;
    const QString from = source.mid(m_root.size() + 1), to = target.mid(m_root.size() + 1);
    if (templateFolder() == source)
        m_settings.setValue(QStringLiteral("templateFolder"), to);
    const QString daily = m_settings.value(QStringLiteral("dailyTemplate")).toString();
    if (daily == from)
        m_settings.setValue(QStringLiteral("dailyTemplate"), to);
    else if (daily.startsWith(from + QLatin1Char('/')))
        m_settings.setValue(QStringLiteral("dailyTemplate"), to + daily.mid(from.size()));
}

// ---------------------------------------------------------------- daily notes

QString NoteStore::dailyFolder() const
{
    return m_settings.value(QStringLiteral("dailyFolder"), QStringLiteral("Daily")).toString();
}

QString NoteStore::dailyNotePath(const QString &isoDate) const
{
    const QString folder = dailyFolder();
    return QDir::cleanPath(m_root + QLatin1Char('/') + folder + QLatin1Char('/') + isoDate + QStringLiteral(".md"));
}

QString NoteStore::openDailyNote(const QString &isoDate)
{
    const QDate date = QDate::fromString(isoDate, Qt::ISODate);
    if (!date.isValid())
        return {};
    const QString path = dailyNotePath(isoDate);
    if (QFileInfo(path).isFile())
        return path;
    QString source = QStringLiteral("# {{date:dddd d MMMM yyyy}}\n\n");
    const QString chosen = m_settings.value(QStringLiteral("dailyTemplate")).toString();
    if (!chosen.isEmpty()) {
        const QString t = m_root + QLatin1Char('/') + chosen;
        if (QFileInfo(t).isFile())
            source = readNote(t);
        else
            emit errorOccurred(tr("The daily note template “%1” is gone").arg(QFileInfo(chosen).completeBaseName()));
    }
    const Templates::Filled filled = Templates::fill(source, isoDate, QDateTime(date, QTime::currentTime()));
    return writeNew(path, filled.text, filled.cursor) ? path : QString();
}

QVariantList NoteStore::dailyNoteDays(int year, int month) const
{
    QVariantList out;
    const QString dir = QFileInfo(dailyNotePath(QStringLiteral("2000-01-01"))).absolutePath();
    const QString prefix = QStringLiteral("%1-%2-").arg(year, 4, 10, QLatin1Char('0')).arg(month, 2, 10, QLatin1Char('0'));
    for (const NoteInfo &n : m_notes) {
        if (QFileInfo(n.path).absolutePath() != dir || !n.name.startsWith(prefix))
            continue;
        const QDate d = QDate::fromString(n.name, Qt::ISODate);
        if (d.isValid())
            out << d.day();
    }
    return out;
}

bool NoteStore::isDailyNote(const QString &path) const
{
    const QFileInfo fi(path);
    return fi.absolutePath() == QFileInfo(dailyNotePath(QStringLiteral("2000-01-01"))).absolutePath()
        && QDate::fromString(fi.completeBaseName(), Qt::ISODate).isValid();
}

QString NoteStore::adjacentDailyNote(const QString &path, int direction) const
{
    const QString dir = QFileInfo(dailyNotePath(QStringLiteral("2000-01-01"))).absolutePath();
    QDate from = isDailyNote(path) ? QDate::fromString(QFileInfo(path).completeBaseName(), Qt::ISODate)
                                   : QDate::currentDate();
    QString best;
    QDate bestDate;
    for (const NoteInfo &n : m_notes) {
        if (QFileInfo(n.path).absolutePath() != dir)
            continue;
        const QDate d = QDate::fromString(n.name, Qt::ISODate);
        if (!d.isValid())
            continue;
        if (direction < 0 ? d < from && (!bestDate.isValid() || d > bestDate)
                          : d > from && (!bestDate.isValid() || d < bestDate)) {
            best = n.path;
            bestDate = d;
        }
    }
    return best;
}

// ---------------------------------------------------------------- graph

QVariantMap NoteStore::graphData(const QVariantMap &options) const
{
    const bool includeUnresolved = options.value(QStringLiteral("unresolved")).toBool();
    const bool includeUnlinked = options.value(QStringLiteral("unlinked"), true).toBool();
    const QString center = options.value(QStringLiteral("center")).toString();
    const int depth = options.value(QStringLiteral("depth"), 1).toInt();
    const Search::Query query = Search::parse(options.value(QStringLiteral("query")).toString(), Search::Options());
    const bool byTag = options.value(QStringLiteral("groupBy")).toString() == QLatin1String("tag");
    const bool byFolder = options.value(QStringLiteral("groupBy")).toString() == QLatin1String("folder");

    // the groups a note is in: its top folder, or the top level of each of its tags
    const auto groupKeys = [&](const NoteInfo &n) {
        QStringList keys;
        if (byFolder) {
            keys << relativeFolder(n.path).section(QLatin1Char('/'), 0, 0);
        } else if (byTag) {
            for (const QString &t : n.tags) {
                const QString top = t.section(QLatin1Char('/'), 0, 0);
                if (!keys.contains(top, Qt::CaseInsensitive))
                    keys << top;
            }
        }
        return keys;
    };
    // the biggest groups over all notes, whatever is shown, so colours stay the same
    constexpr int maxGroups = 7;
    QHash<QString, int> groupIndex; // lowercase key -> index
    QVariantList groups;
    if (byTag || byFolder) {
        QMap<QString, QPair<QString, int>> counts; // lowercase key -> (name, notes)
        for (const NoteInfo &n : m_notes) {
            if (inTemplates(n.path))
                continue;
            const QStringList keys = groupKeys(n);
            for (const QString &k : keys) {
                auto &c = counts[k.toLower()];
                if (c.first.isEmpty())
                    c.first = k;
                ++c.second;
            }
        }
        QStringList order = counts.keys();
        std::stable_sort(order.begin(), order.end(),
                         [&](const QString &a, const QString &b) { return counts[a].second > counts[b].second; });
        for (const QString &k : std::as_const(order)) {
            if (groups.size() == maxGroups)
                break;
            groupIndex.insert(k, int(groups.size()));
            groups << counts[k].first;
        }
    }
    const auto groupOf = [&](const NoteInfo &n) {
        const QStringList keys = groupKeys(n);
        for (const QString &k : keys)
            if (groupIndex.contains(k.toLower()))
                return groupIndex.value(k.toLower());
        return keys.isEmpty() ? -1 : int(groups.size());
    };

    QHash<QString, int> index;
    QVariantList nodes;
    QVector<QPair<int, int>> edges;
    QVector<int> degree;
    QSet<quint64> seenEdges;

    auto nodeFor = [&](const QString &key, const QString &path, const QString &name, bool unresolved) {
        auto it = index.constFind(key);
        if (it != index.constEnd())
            return *it;
        const int id = nodes.size();
        index.insert(key, id);
        nodes << QVariantMap{{"path", path}, {"name", name}, {"unresolved", unresolved}, {"group", -1},
                             {"folder", path.isEmpty() ? QString() : relativeFolder(path)}};
        degree << 0;
        return id;
    };

    QStringList paths = m_notes.keys();
    // templates link to placeholders, not notes
    paths.erase(std::remove_if(paths.begin(), paths.end(),
                               [&](const QString &p) {
        if (p == center)
            return false;
        const NoteInfo &n = *m_notes.constFind(p);
        return inTemplates(p) || !Search::passesFilters(query, n.name, relativeFolder(p), n.tags)
            || (query.hasText() && !n.name.contains(query.text, Qt::CaseInsensitive));
    }), paths.end());
    std::sort(paths.begin(), paths.end());
    for (const QString &p : std::as_const(paths))
        nodeFor(p, p, m_notes.value(p).name, false);
    if (byTag || byFolder)
        for (int i = 0; i < paths.size(); ++i) {
            QVariantMap m = nodes[i].toMap();
            m.insert(QStringLiteral("group"), groupOf(m_notes[paths[i]]));
            nodes[i] = m;
        }
    for (const QString &p : std::as_const(paths)) {
        const NoteInfo &n = m_notes[p];
        const int a = index.value(p);
        for (const QString &raw : n.links) {
            const QString target = resolveRaw(raw, p);
            int b;
            if (target.isEmpty()) {
                if (!includeUnresolved || raw.startsWith(QLatin1String("md:")))
                    continue;
                b = nodeFor(QStringLiteral("?") + raw.toLower(), QString(), raw, true);
            } else {
                if (target == p)
                    continue;
                if (!index.contains(target))
                    continue;
                b = index.value(target);
            }
            const quint64 k = quint64(qMin(a, b)) << 32 | quint64(qMax(a, b));
            if (seenEdges.contains(k))
                continue;
            seenEdges.insert(k);
            edges.append({a, b});
            ++degree[a];
            ++degree[b];
        }
    }

    // local graph: keep nodes within `depth` steps of the center note
    QVector<bool> keep(nodes.size(), center.isEmpty());
    if (!center.isEmpty() && index.contains(center)) {
        QVector<QVector<int>> adj(nodes.size());
        for (const auto &e : std::as_const(edges)) {
            adj[e.first] << e.second;
            adj[e.second] << e.first;
        }
        QVector<int> dist(nodes.size(), -1);
        QVector<int> queue{index.value(center)};
        dist[queue.first()] = 0;
        for (int qi = 0; qi < queue.size(); ++qi) {
            const int v = queue[qi];
            keep[v] = true;
            if (dist[v] >= depth)
                continue;
            for (int w : adj[v])
                if (dist[w] < 0) {
                    dist[w] = dist[v] + 1;
                    queue << w;
                }
        }
    }

    QVector<int> remap(nodes.size(), -1);
    QVariantList outNodes, outEdges;
    for (int i = 0; i < nodes.size(); ++i) {
        if (!keep[i] || (!includeUnlinked && center.isEmpty() && degree[i] == 0))
            continue;
        remap[i] = outNodes.size();
        QVariantMap m = nodes[i].toMap();
        m.insert("degree", degree[i]);
        outNodes << m;
    }
    for (const auto &e : std::as_const(edges))
        if (remap[e.first] >= 0 && remap[e.second] >= 0)
            outEdges << QVariant(QVariantList{remap[e.first], remap[e.second]});
    return {{"nodes", outNodes}, {"edges", outEdges}, {"groups", groups}};
}

// ---------------------------------------------------------------- attachments

QString NoteStore::attachmentFolder() const
{
    return m_settings.value(QStringLiteral("attachmentFolder"), QStringLiteral("Attachments")).toString();
}

QString NoteStore::attachmentDir() const
{
    return QDir::cleanPath(m_root + QLatin1Char('/') + attachmentFolder());
}

QString NoteStore::uniqueFilePath(const QString &dir, const QString &fileName) const
{
    const QFileInfo fi(fileName);
    const QString base = fi.completeBaseName();
    const QString suffix = fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix();
    QString p = dir + QLatin1Char('/') + fileName;
    for (int i = 2; QFileInfo::exists(p); ++i)
        p = dir + QLatin1Char('/') + base + QLatin1Char(' ') + QString::number(i) + suffix;
    return p;
}

QString NoteStore::embedFor(const QString &path) const
{
    const QFileInfo fi(path);
    const QString s = fi.suffix().toLower();
    if (s == QLatin1String("md") || s == QLatin1String("markdown"))
        return QStringLiteral("[[%1]]").arg(linkTextFor(path, QString()));
    static const QSet<QString> images{"png", "jpg", "jpeg", "gif", "webp", "bmp", "svg", "avif"};
    return images.contains(s) ? QStringLiteral("![[%1]]").arg(fi.fileName())
                              : QStringLiteral("[[%1]]").arg(fi.fileName());
}

QString NoteStore::importFiles(const QVariantList &urls, const QString &notePath)
{
    Q_UNUSED(notePath);
    QStringList embeds;
    for (const QVariant &v : urls) {
        const QUrl url = v.toUrl();
        if (!url.isLocalFile())
            continue;
        const QString src = QDir::cleanPath(url.toLocalFile());
        const QFileInfo fi(src);
        if (!fi.isFile())
            continue;
        QString dest = src;
        if (!insideRoot(src)) {
            QDir().mkpath(attachmentDir());
            dest = uniqueFilePath(attachmentDir(), fi.fileName());
            if (!QFile::copy(src, dest)) {
                emit errorOccurred(tr("Couldn't copy “%1”").arg(fi.fileName()));
                continue;
            }
        }
        embeds << embedFor(dest);
    }
    if (!embeds.isEmpty())
        rebuild();
    return embeds.join(QLatin1Char('\n'));
}

QString NoteStore::pasteClipboardAttachment(const QString &notePath)
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (!mime)
        return {};
    // files copied in a file manager
    if (mime->hasUrls()) {
        QVariantList local;
        for (const QUrl &u : mime->urls())
            if (u.isLocalFile())
                local << u;
        if (!local.isEmpty() && local.size() == mime->urls().size())
            return importFiles(local, notePath);
    }
    // image data (screenshots, "Copy image" in a browser) when there's no real text
    if (mime->hasImage()) {
        const QString text = mime->text().trimmed();
        if (!text.isEmpty() && !text.startsWith(QLatin1String("http")))
            return {};
        const QImage img = qvariant_cast<QImage>(mime->imageData());
        if (img.isNull())
            return {};
        QDir().mkpath(attachmentDir());
        const QString name = QStringLiteral("Pasted image %1.png")
                                 .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMddHHmmss")));
        const QString dest = uniqueFilePath(attachmentDir(), name);
        if (!img.save(dest, "PNG")) {
            emit errorOccurred(tr("Couldn't save the pasted image"));
            return {};
        }
        rebuild();
        return embedFor(dest);
    }
    return {};
}

bool NoteStore::setRootPath(const QString &path)
{
    QString p = path.trimmed();
    if (p.startsWith(QLatin1String("file://")))
        p = QUrl(p).toLocalFile();
    if (p.startsWith(QLatin1String("~/")))
        p = QDir::homePath() + p.mid(1);
    if (p.isEmpty())
        return false;
    p = QDir::cleanPath(QDir(p).absolutePath());
    if (p == m_root)
        return true;
    if (!QDir().mkpath(p)) {
        emit errorOccurred(tr("Couldn't use %1 as the notes folder").arg(p));
        return false;
    }
    // forget everything about the old folder
    setOpenNote(QString());
    const QStringList watched = m_watcher.directories() + m_watcher.files();
    if (!watched.isEmpty())
        m_watcher.removePaths(watched);
    m_notes.clear();
    m_nameIndex.clear();
    m_lastKnown.clear();
    m_expanded.clear();
    m_root = p;
    m_history.setRoot(m_root);
    m_settings.setValue(QStringLiteral("notesDir"), p);
    m_settings.remove(QStringLiteral("expanded"));
    m_settings.remove(QStringLiteral("pinned"));
    m_settings.remove(QStringLiteral("recent"));
    m_settings.remove(QStringLiteral("tabs"));
    m_settings.remove(QStringLiteral("folds"));
    m_settings.remove(QStringLiteral("dailyTemplate"));
    if (!m_filter.isEmpty()) {
        m_filter.clear();
        emit filterChanged();
    }
    beginResetModel();
    m_nodes.clear();
    endResetModel();
    rebuild();
    emit rootPathChanged();
    emit pinnedChanged();
    emit dailyFolderChanged();
    m_indexSignal.start();
    return true;
}
