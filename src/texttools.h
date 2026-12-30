#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

// Editing operations on Markdown text: lists, lines, tables and pasting.
// Each takes the note's text and the selection, and returns what to change:
//   {start, length, replacement, selStart, selEnd}
// or an empty map when there's nothing to do. Nothing here touches the editor,
// which applies the change as one undo step.
class TextTools : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // Tab / Shift+Tab: list items move a level with their nested items, and
    // numbered lists are renumbered. Other lines are only indented when the
    // selection spans several of them.
    Q_INVOKABLE QVariantMap indent(const QString &text, int s, int e, bool outdent) const;
    // Alt+Up / Alt+Down: list items move past their neighbour with their
    // nested items; table rows stay inside the table
    Q_INVOKABLE QVariantMap moveLines(const QString &text, int s, int e, int dir) const;
    // fixes the numbers of the numbered list at pos
    Q_INVOKABLE QVariantMap renumber(const QString &text, int pos) const;
    // typing something (a new item) into a numbered list, and renumbering it
    Q_INVOKABLE QVariantMap insertRenumbered(const QString &text, int pos, const QString &what) const;
    // callouts: [{name, label, color, icon}]
    Q_INVOKABLE QVariantList calloutTypes() const;
    // makes the selected lines a callout, or changes the type of the one they're in;
    // an empty type turns it back into a plain quote
    Q_INVOKABLE QVariantMap setCallout(const QString &text, int s, int e, const QString &type) const;
    // the type of the callout at a position, or an empty string
    Q_INVOKABLE QString calloutAt(const QString &text, int pos) const;
    // the task on a line: {due}, its date or an empty string; empty if there's no task
    Q_INVOKABLE QVariantMap taskAt(const QString &text, int pos) const;
    // sets the due date of the selected tasks; an empty one removes it
    Q_INVOKABLE QVariantMap setDue(const QString &text, int s, int e, const QString &iso) const;
    // checkboxes for every selected line: add, tick, or untick
    Q_INVOKABLE QVariantMap toggleTasks(const QString &text, int s, int e) const;

    // tables: {row, col, rows, cols} (row 0 is the header), or empty
    Q_INVOKABLE QVariantMap tableAt(const QString &text, int pos) const;
    // lines the table up and selects a cell: op is "next", "prev", "down" or
    // "format". Moving past the last row adds one.
    Q_INVOKABLE QVariantMap tableMove(const QString &text, int pos, const QString &op) const;
    // "rowAbove", "rowBelow", "colLeft", "colRight", "deleteRow", "deleteCol",
    // "alignLeft", "alignCenter", "alignRight"
    Q_INVOKABLE QVariantMap tableEdit(const QString &text, int pos, const QString &op) const;
    Q_INVOKABLE QVariantMap insertTable(const QString &text, int s, int e, int rows, int cols) const;

    // what pasting the clipboard should insert instead of its plain text (a
    // link around the selection, or a web page's formatting as Markdown)
    Q_INVOKABLE QVariantMap smartPaste(const QString &text, int s, int e) const;
    static QVariantMap smartPasteFrom(const QString &text, int s, int e, const QString &plain, const QString &html);
    // "" if the HTML has no formatting worth keeping
    static QString htmlToMarkdown(const QString &html);
};
