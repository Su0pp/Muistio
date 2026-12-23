#include "trash.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrl>

#include <algorithm>
#include <unistd.h>

namespace {

struct Bin {
    QString dir;  // holds files/ and info/
    QString base; // relative paths in it start here
};

// the home trash, and the ones on the drive the notes are on
QVector<Bin> bins(const QString &root)
{
    QVector<Bin> out;
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    out.append({data + QStringLiteral("/Trash"), data});
    QString there = root; // the drive is only known for folders that exist
    while (!QFileInfo::exists(there) && there.contains(QLatin1Char('/')))
        there = there.left(there.lastIndexOf(QLatin1Char('/')));
    const QString top = QStorageInfo(there.isEmpty() ? QStringLiteral("/") : there).rootPath();
    if (!top.isEmpty()) {
        const QString uid = QString::number(getuid());
        const QString prefix = top == QLatin1String("/") ? QString() : top;
        out.append({prefix + QStringLiteral("/.Trash/") + uid, top});
        out.append({prefix + QStringLiteral("/.Trash-") + uid, top});
    }
    return out;
}

// Paths are meant to be percent-encoded, but some Qt versions write them as they
// are. A character that encoding would have replaced gives that away.
bool isEncoded(const QByteArray &path)
{
    const auto hex = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); };
    for (int i = 0; i < path.size(); ++i) {
        const char c = path.at(i);
        if (c <= ' ' || c > '~' || c == '#' || c == '?')
            return false;
        if (c == '%' && !(i + 2 < path.size() && hex(path.at(i + 1)) && hex(path.at(i + 2))))
            return false;
    }
    return true;
}

bool readInfo(const QString &infoPath, const QString &base, Trash::Item *item)
{
    QFile f(infoPath);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    bool inGroup = false;
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray &raw : lines) {
        const QByteArray line = raw.endsWith('\r') ? raw.chopped(1) : raw;
        if (line.startsWith('[')) {
            inGroup = line == "[Trash Info]";
        } else if (inGroup && item->original.isEmpty() && line.startsWith("Path=")) {
            const QByteArray path = line.mid(5);
            const QString p = isEncoded(path) ? QUrl::fromPercentEncoding(path) : QString::fromUtf8(path);
            item->original = QDir::cleanPath(QDir::isAbsolutePath(p) ? p : base + QLatin1Char('/') + p);
        } else if (inGroup && line.startsWith("DeletionDate=")) {
            item->deleted = QDateTime::fromString(QString::fromLatin1(line.mid(13)), Qt::ISODate);
        }
    }
    return !item->original.isEmpty();
}

bool copyTree(const QString &from, const QString &to)
{
    const QFileInfo fi(from);
    if (fi.isSymLink())
        return QFile::link(fi.symLinkTarget(), to);
    if (!fi.isDir())
        return QFile::copy(from, to);
    if (!QDir().mkpath(to))
        return false;
    QDirIterator it(from, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        const QString p = it.next();
        if (!copyTree(p, to + QLatin1Char('/') + it.fileName()))
            return false;
    }
    return true;
}

bool removeTree(const QString &path)
{
    const QFileInfo fi(path);
    return fi.isDir() && !fi.isSymLink() ? QDir(path).removeRecursively() : QFile::remove(path);
}

} // namespace

namespace Trash {

QVector<Item> list(const QString &root)
{
    QVector<Item> out;
    const QString prefix = QDir::cleanPath(root) + QLatin1Char('/');
    // when the notes folder is a link, a file manager may have noted the real path
    const QString canonical = QFileInfo(root).canonicalFilePath(); // empty if the folder is missing
    const QString real = canonical.isEmpty() ? prefix : canonical + QLatin1Char('/');
    const QVector<Bin> all = bins(root);
    for (const Bin &bin : all) {
        const QDir info(bin.dir + QStringLiteral("/info"));
        const QStringList names = info.entryList({QStringLiteral("*.trashinfo")}, QDir::Files | QDir::Hidden);
        for (const QString &n : names) {
            Item item;
            item.info = info.absoluteFilePath(n);
            if (!readInfo(item.info, bin.base, &item))
                continue;
            if (real != prefix && item.original.startsWith(real))
                item.original = prefix + item.original.mid(real.size());
            if (!item.original.startsWith(prefix))
                continue;
            item.file = bin.dir + QStringLiteral("/files/") + n.chopped(10); // ".trashinfo"
            const QFileInfo fi(item.file);
            if (fi.exists() || fi.isSymLink())
                out.append(item);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Item &a, const Item &b) { return a.deleted > b.deleted; });
    return out;
}

QString put(const QString &path)
{
    // Qt makes the trash folder, but not the ones above it
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    QString now;
    if (!QFile::moveToTrash(path, &now))
        return {};
    const QFileInfo fi(now);
    const QString info =
        QDir::cleanPath(fi.absolutePath() + QStringLiteral("/../info/") + fi.fileName() + QStringLiteral(".trashinfo"));

    // encode the path if Qt didn't, so file managers read it right
    QFile f(info);
    if (f.open(QIODevice::ReadOnly)) {
        QList<QByteArray> lines = f.readAll().split('\n');
        f.close();
        for (QByteArray &line : lines) {
            if (!line.startsWith("Path=") || (isEncoded(line.mid(5)) && !path.contains(QLatin1Char('%'))))
                continue;
            // relative to the drive, or absolute: Qt chose which
            const bool absolute = line.mid(5).startsWith('/');
            const QString full = QFileInfo(path).absoluteFilePath();
            const QString top = QStorageInfo(fi.absolutePath()).rootPath();
            QString p = full;
            if (!absolute)
                p = top == QLatin1String("/") ? full.mid(1) : full.mid(top.size() + 1);
            line = "Path=" + QUrl::toPercentEncoding(p, "/");
            QSaveFile out(info);
            if (out.open(QIODevice::WriteOnly)) {
                out.write(lines.join('\n'));
                out.commit();
            }
            break;
        }
    }
    return info;
}

QString restore(const Item &item)
{
    const QFileInfo was(item.original);
    if (!QDir().mkpath(was.absolutePath()))
        return {};
    QString target = item.original;
    const bool dir = QFileInfo(item.file).isDir();
    const QString base = was.absolutePath() + QLatin1Char('/') + (dir ? was.fileName() : was.completeBaseName());
    const QString suffix = dir || was.suffix().isEmpty() ? QString() : QLatin1Char('.') + was.suffix();
    for (int i = 2; QFileInfo::exists(target); ++i)
        target = base + QLatin1Char(' ') + QString::number(i) + suffix;

    if (!QDir().rename(item.file, target)) { // on another drive
        if (!copyTree(item.file, target)) {
            removeTree(target); // the trash still has all of it
            return {};
        }
        removeTree(item.file);
    }
    QFile::remove(item.info);
    return target;
}

bool remove(const Item &item)
{
    if (!removeTree(item.file))
        return false;
    QFile::remove(item.info);
    return true;
}

} // namespace Trash
