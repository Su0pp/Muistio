#pragma once

#include <QDateTime>
#include <QString>

// Placeholders in template notes: {{date}}, {{time}}, {{title}}, {{yesterday}},
// {{tomorrow}} and {{cursor}}. Dates and times take a format: {{date:dddd d MMMM}}
namespace Templates {

struct Filled {
    QString text;
    int cursor = -1; // where {{cursor}} was, or the end of the text
};

Filled fill(const QString &text, const QString &title, const QDateTime &when);

// Obsidian writes formats as YYYY-MM-DD and [quoted text], Qt as yyyy-MM-dd and 'quoted text'
QString qtFormat(const QString &format);

} // namespace Templates
