#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// Callouts: quotes that start with a type, as Obsidian and GitHub write them.
//
//   > [!tip] A title of its own
//   > What it says, in ordinary Markdown.
//
// A "-" after the type starts it collapsed, a "+" open but collapsible.
namespace Callouts {

struct Type {
    QString name;
    QString label;
    QString color; // a colour's name in the theme
    QString icon;
};

struct Header {
    bool valid = false;
    int prefix = 0;   // length of "> [!tip]- ", up to the title
    int typeAt = 0;   // where the type's name is
    int typeLength = 0;
    Type type;
    QChar fold;       // '-', '+' or null
    QString title;    // as written, or empty
};

struct Range {
    int first = 0, last = 0; // lines
    Header header;
    QString key;             // for remembering that it was opened or collapsed
    bool collapsed(const QStringList &toggled) const
    {
        return !header.fold.isNull() && (header.fold == QLatin1Char('-')) != toggled.contains(key);
    }
};

const QVector<Type> &types();
Type find(const QString &name); // aliases too; unknown names look like a note
Header parse(const QString &line);
bool isQuoteLine(const QString &line);
QString unquoted(const QString &line);    // without one level of "> "
QVector<Range> find(const QStringList &lines); // the outermost ones, in a whole note

} // namespace Callouts
