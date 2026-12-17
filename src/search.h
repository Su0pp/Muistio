#pragma once

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

// Search queries shared by find-in-note, the search panel and the file
// tree filter.
//
// A query is text to look for plus optional filters that pick which notes to
// look in:  tag:recipes  path:Projects/Linux  file:todo  (quote values that
// contain spaces: path:"My folder"). Filters can repeat; all must match.
namespace Search {

struct Options {
    bool caseSensitive = false;
    bool wholeWord = false;
    bool regex = false;

    static Options fromMap(const QVariantMap &m)
    {
        Options o;
        o.caseSensitive = m.value(QStringLiteral("caseSensitive")).toBool();
        o.wholeWord = m.value(QStringLiteral("wholeWord")).toBool();
        o.regex = m.value(QStringLiteral("regex")).toBool();
        return o;
    }
};

struct Query {
    QStringList tags;  // lowercase, without '#'
    QStringList paths; // lowercase, matched against the folder path relative to the notes folder
    QStringList files; // lowercase, matched against the note name
    QString text;      // what to look for inside notes (may be empty)
    QRegularExpression re;
    QString error;     // set when the text is an invalid regular expression
    bool regex = false;

    bool hasText() const { return !text.isEmpty(); }
    bool hasFilters() const { return !tags.isEmpty() || !paths.isEmpty() || !files.isEmpty(); }
    bool isEmpty() const { return !hasText() && !hasFilters(); }
};

struct Match {
    int start = 0;
    int length = 0;
    QString replacement; // filled when a replacement was asked for
};

// withFilters = false treats the whole query as text (find in note).
Query parse(const QString &query, const Options &opts, bool withFilters = true);

// Whether a note passes the query's filters (not its text).
bool passesFilters(const Query &q, const QString &name, const QString &relativeFolder, const QStringList &tags);

// Every non-empty match of the query's text. With a replacement, each match
// also gets its replacement text: in regex mode $1 / \1 and $0 / $& refer to
// captured groups; otherwise the replacement is used as is.
QVector<Match> findAll(const QString &text, const Query &q, const QString *replacement = nullptr,
                       int limit = -1);

// Applies the matches (from findAll with a replacement) to the text.
QString applyReplacements(const QString &text, const QVector<Match> &matches);

} // namespace Search
