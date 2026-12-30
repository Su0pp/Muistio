#pragma once

#include <QDate>
#include <QString>
#include <QVariantList>

// Due dates on tasks, written in the task's text: "- [ ] Pay rent @2026-12-31".
// The forms used by Obsidian's plugins are understood too: "📅 2026-12-31"
// (Tasks), "@{2026-12-31}" (Kanban) and "[due:: 2026-12-31]" (Dataview).
namespace DueDate {

struct Found {
    int start = -1; // the whole mark, with whatever is written around the date
    int length = 0;
    int dateAt = -1; // the ten characters of the date
    QDate date;
    bool valid() const { return start >= 0; }
};

// the first date in a task's text
Found find(const QString &text);
// the text without the date
QString strip(const QString &text);
// the text with this date, in the form it already uses; an invalid date removes it
QString with(const QString &text, const QDate &date);

// "tomorrow", "fri", "next week", "in 3 days", "31.12.", "31 dec"; invalid if it isn't a date
QDate parse(const QString &words, const QDate &today);
// "@tomorrow" and the like in a text become "@2026-12-31"
QString resolve(const QString &text, const QDate &today);
// what "@…" could be completed to: [{name, folder, iso}] (folder is the date, shown beside it)
QVariantList suggest(const QString &query, const QDate &today);

QString label(const QDate &date, const QDate &today); // "Today", "Fri 2 Jan"
QString fullLabel(const QDate &date);                 // for paper, where "Today" means nothing
// "overdue", "today", "later", or "done" for a finished task
QString state(const QDate &date, const QDate &today, bool done);

} // namespace DueDate
