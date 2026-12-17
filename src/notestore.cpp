#include "notestore.h"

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
#include <QSaveFile>
#include <QRegularExpression>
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
    m_indexSignal.setSingleShot(true);
    m_indexSignal.setInterval(200);
    connect(&m_indexSignal, &QTimer::timeout, this, &NoteStore::indexChanged);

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
    const bool tagFilter = m_filter.startsWith(QLatin1String("tag:"), Qt::CaseInsensitive);
    QString tagQuery = tagFilter ? m_filter.mid(4).trimmed().toLower() : QString();
    if (tagQuery.startsWith(QLatin1Char('#')))
        tagQuery.remove(0, 1);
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
            const bool selfMatch = !tagFilter && n.name.contains(m_filter, Qt::CaseInsensitive);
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
        if (tagFilter) {
            const auto it = m_notes.constFind(n.path);
            bool has = false;
            if (it != m_notes.constEnd())
                for (const QString &t : it->tags) {
                    const QString l = t.toLower();
                    if (l == tagQuery || l.startsWith(tagQuery + QLatin1Char('/'))) {
                        has = true;
                        break;
                    }
                }
            if (!has)
                continue;
        } else if (filtering && !name.contains(m_filter, Qt::CaseInsensitive)) {
            const auto it = m_notes.constFind(n.path);
            if (it == m_notes.constEnd() || !it->text.contains(m_filter, Qt::CaseInsensitive))
                continue;
            n.snippet = snippetFor(it->text, m_filter);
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

    emit aboutToModifyFiles(); // lets the editor flush unsaved text first
    // rewrite [[links]] while the index still knows the old name
    const bool updateLinks = m_settings.value(QStringLiteral("updateLinks"), true).toBool();
    const int updated = (fi.isDir() || !updateLinks) ? 0 : updateLinksAfterRename(source, target);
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
    movePinned(source, target);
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
    removePinned(path);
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
    QString n = name.trimmed();
    n.replace(QLatin1Char('/'), QLatin1Char(' '));
    while (n.startsWith(QLatin1Char('.')))
        n.remove(0, 1);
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
    expandTo(path);
    rebuild();
    return path;
}

int NoteStore::taskCharPos(const QString &text, int ordinal) const
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
    static const QRegularExpression taskRe(
        QStringLiteral("^(\\s*(?:>\\s?)*(?:[-*+]|\\d+[.)])\\s+)\\[( |x|X)\\](?=\\s|$)"));
    int count = 0;
    int lineStart = 0;
    bool inFence = false;
    const int n = text.size();
    while (lineStart <= n) {
        int lineEnd = text.indexOf(QLatin1Char('\n'), lineStart);
        if (lineEnd < 0)
            lineEnd = n;
        const QString line = text.mid(lineStart, lineEnd - lineStart);
        if (fenceRe.match(line).hasMatch()) {
            inFence = !inFence;
        } else if (!inFence) {
            const auto m = taskRe.match(line);
            if (m.hasMatch()) {
                if (count == ordinal)
                    return lineStart + m.capturedLength(1) + 1;
                ++count;
            }
        }
        lineStart = lineEnd + 1;
    }
    return -1;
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
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
    static const QRegularExpression codeRe(QStringLiteral("(`+).+?\\1"));
    static const QRegularExpression wikiRe(QStringLiteral("!?\\[\\[([^\\[\\]|#\\n]*)(?:#[^\\[\\]|\\n]*)?(?:\\|[^\\]\\n]*)?\\]\\]"));
    static const QRegularExpression mdRe(QStringLiteral("(?<!!)\\[[^\\]\\n]*\\]\\(([^)\\s]+\\.md)(?:#[^)\\s]*)?\\)"));
    QStringList out;
    bool inFence = false;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (fenceRe.match(line).hasMatch()) {
            inFence = !inFence;
            continue;
        }
        if (inFence)
            continue;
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

int NoteStore::updateLinksAfterRename(const QString &oldPath, const QString &newPath)
{
    // called before the file is renamed: index and disk still have the old name
    const QString oldName = QFileInfo(oldPath).completeBaseName();
    const QString newName = QFileInfo(newPath).completeBaseName();
    const QString oldRel = oldPath.mid(m_root.size() + 1).chopped(QFileInfo(oldPath).suffix().size() + 1);
    const QString newRel = newPath.mid(m_root.size() + 1).chopped(QFileInfo(newPath).suffix().size() + 1);
    static const QRegularExpression wikiRe(QStringLiteral("(!?\\[\\[)([^\\[\\]|#\\n]*)((?:#[^\\[\\]|\\n]*)?(?:\\|[^\\]\\n]*)?\\]\\])"));

    int changedFiles = 0;
    const QList<NoteInfo> notes = m_notes.values();
    for (const NoteInfo &n : notes) {
        const QString from = n.path;
        bool refers = false;
        for (const QString &raw : n.links)
            if (!raw.startsWith(QLatin1String("md:")) && resolveWikiLink(raw, from) == oldPath) {
                refers = true;
                break;
            }
        if (!refers)
            continue;
        QString out;
        int last = 0;
        bool changed = false;
        for (auto it = wikiRe.globalMatch(n.text); it.hasNext();) {
            const auto m = it.next();
            const QString target = m.captured(2).trimmed();
            if (target.isEmpty() || resolveWikiLink(target, from) != oldPath)
                continue;
            QString replacement;
            if (target.compare(oldRel, Qt::CaseInsensitive) == 0 || target.contains(QLatin1Char('/')))
                replacement = newRel;
            else
                replacement = newName;
            Q_UNUSED(oldName);
            out += n.text.mid(last, m.capturedStart(2) - last) + replacement;
            last = m.capturedEnd(2);
            changed = true;
        }
        if (!changed)
            continue;
        out += n.text.mid(last);
        QSaveFile f(n.path);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(out.toUtf8());
            if (f.commit()) {
                ++changedFiles;
                // let the open note reload from disk (lastKnown differs)
            }
        }
    }
    return changedFiles;
}

// ---------------------------------------------------------------- tags

QStringList NoteStore::parseTags(const QString &text)
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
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
        QString line = lines[i];
        if (fenceRe.match(line).hasMatch()) {
            inFence = !inFence;
            continue;
        }
        if (inFence)
            continue;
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

QVariantList NoteStore::outline(const QString &text) const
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
    return out;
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
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        emit errorOccurred(tr("Couldn't create the daily note"));
        return {};
    }
    const QString heading = QLocale().toString(date, QStringLiteral("dddd d MMMM yyyy"));
    f.write(QStringLiteral("# %1\n\n").arg(heading).toUtf8());
    f.commit();
    expandTo(path);
    rebuild();
    return path;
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

QVariantMap NoteStore::graphData(bool includeUnresolved, const QString &center, int depth) const
{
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
        nodes << QVariantMap{{"path", path}, {"name", name}, {"unresolved", unresolved},
                             {"folder", path.isEmpty() ? QString() : relativeFolder(path)}};
        degree << 0;
        return id;
    };

    QStringList paths = m_notes.keys();
    std::sort(paths.begin(), paths.end());
    for (const QString &p : std::as_const(paths))
        nodeFor(p, p, m_notes.value(p).name, false);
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
        if (!keep[i])
            continue;
        remap[i] = outNodes.size();
        QVariantMap m = nodes[i].toMap();
        m.insert("degree", degree[i]);
        outNodes << m;
    }
    for (const auto &e : std::as_const(edges))
        if (remap[e.first] >= 0 && remap[e.second] >= 0)
            outEdges << QVariant(QVariantList{remap[e.first], remap[e.second]});
    return {{"nodes", outNodes}, {"edges", outEdges}};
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
    m_settings.setValue(QStringLiteral("notesDir"), p);
    m_settings.remove(QStringLiteral("expanded"));
    m_settings.remove(QStringLiteral("pinned"));
    m_settings.remove(QStringLiteral("recent"));
    m_settings.remove(QStringLiteral("tabs"));
    m_settings.remove(QStringLiteral("folds"));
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
