#pragma once

#include <QDateTime>
#include <QString>
#include <QVector>

// The desktop's trash (freedesktop.org trash specification), limited to what
// came from the notes folder. File managers use the same one, so anything
// deleted there shows up here and the other way round.
namespace Trash {

struct Item {
    QString info;     // the .trashinfo file, which identifies the item
    QString file;     // where it is now
    QString original; // where it was
    QDateTime deleted;
};

// everything that was inside `root`, newest first
QVector<Item> list(const QString &root);

// moves a file or folder to the trash; returns its .trashinfo file, or an empty string
QString put(const QString &path);

// puts an item back where it was, or next to it if that name is taken.
// Returns where it went, or an empty string if it couldn't be moved.
QString restore(const Item &item);

bool remove(const Item &item);

} // namespace Trash
