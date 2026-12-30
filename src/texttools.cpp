#include "texttools.h"

#include "callouts.h"
#include "duedate.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include <algorithm>

namespace {

const int kIndent = 4;

const QRegularExpression &itemRe()
{
    static const QRegularExpression re(QStringLiteral("^([ \\t]*)([-*+]|(\\d{1,9})([.)]))([ \\t]+|$)"));
    return re;
}
const QRegularExpression &fenceRe()
{
    static const QRegularExpression re(QStringLiteral("^\\s*(```|~~~)"));
    return re;
}

int columns(const QString &ws)
{
    int n = 0;
    for (const QChar c : ws)
        n += c == QLatin1Char('\t') ? 4 - n % 4 : 1;
    return n;
}
int indentOf(const QString &line)
{
    int i = 0;
    while (i < line.size() && (line[i] == QLatin1Char(' ') || line[i] == QLatin1Char('\t')))
        ++i;
    return columns(line.left(i));
}
bool isItem(const QString &line) { return itemRe().match(line).hasMatch(); }
bool isBlank(const QString &line) { return line.trimmed().isEmpty(); }

// The text as lines, with positions as (line, column)
struct Doc {
    QStringList lines;
    QVector<bool> code; // inside a fenced block

    explicit Doc(const QString &text) : lines(text.split(QLatin1Char('\n')))
    {
        bool in = false;
        for (const QString &l : std::as_const(lines)) {
            const bool fence = fenceRe().match(l).hasMatch();
            code << (in || fence);
            if (fence)
                in = !in;
        }
    }
    void locate(int pos, int &line, int &col) const
    {
        for (line = 0; line < lines.size() - 1 && pos > lines[line].size(); ++line)
            pos -= int(lines[line].size()) + 1;
        col = qBound(0, pos, int(lines[line].size()));
    }
    int position(int line, int col) const
    {
        int p = 0;
        for (int i = 0; i < line; ++i)
            p += int(lines[i].size()) + 1;
        return p + qBound(0, col, int(lines[line].size()));
    }
    QString text() const { return lines.join(QLatin1Char('\n')); }
};

// The smallest replacement that turns one text into the other
QVariantMap change(const QString &from, const QString &to, int selStart, int selEnd)
{
    int a = 0;
    const int max = int(qMin(from.size(), to.size()));
    while (a < max && from[a] == to[a])
        ++a;
    int b = 0;
    while (b < max - a && from[from.size() - 1 - b] == to[to.size() - 1 - b])
        ++b;
    return {{"start", a}, {"length", int(from.size()) - a - b}, {"replacement", to.mid(a, to.size() - a - b)},
            {"selStart", selStart}, {"selEnd", selEnd}};
}

// ---------------------------------------------------------------- lists

// the list around a line: items and their indented continuation lines
bool listAround(const Doc &d, int line, int &first, int &last)
{
    auto part = [&d](int i) {
        return i >= 0 && i < d.lines.size() && !d.code[i] && !isBlank(d.lines[i])
               && (isItem(d.lines[i]) || indentOf(d.lines[i]) > 0);
    };
    if (!part(line))
        return false;
    first = last = line;
    while (part(first - 1))
        --first;
    while (part(last + 1))
        ++last;
    return true;
}

// the last line that belongs to the item: deeper lines right below it
int itemEnd(const Doc &d, int line)
{
    const int ind = indentOf(d.lines[line]);
    int end = line;
    while (end + 1 < d.lines.size() && !isBlank(d.lines[end + 1]) && !d.code[end + 1]
           && indentOf(d.lines[end + 1]) > ind)
        ++end;
    return end;
}

int numberOf(const QString &line)
{
    const auto m = itemRe().match(line);
    return m.hasMatch() && !m.captured(3).isEmpty() ? m.captured(3).toInt() : -1;
}

// Renumbers the numbered lists in a range. `start` is what the first
// top-level item keeps counting from. Lists numbered 1. 1. 1. on purpose
// are left alone (allSame, judged before the edit).
void renumberRange(Doc &d, int first, int last, int start, int *caretLine = nullptr, int *caretCol = nullptr,
                   int *caretLine2 = nullptr, int *caretCol2 = nullptr)
{
    struct Level { int indent; int next; bool ordered; };
    QVector<Level> levels;
    bool any = false;
    for (int i = first; i <= last; ++i) {
        const auto m = itemRe().match(d.lines[i]);
        if (!m.hasMatch())
            continue;
        const int ind = columns(m.captured(1));
        const bool ordered = !m.captured(3).isEmpty();
        while (!levels.isEmpty() && levels.last().indent > ind)
            levels.removeLast();
        if (levels.isEmpty() || levels.last().indent < ind)
            levels.append({ind, !any && ordered ? start : 1, ordered});
        else if (levels.last().ordered != ordered) // the kind of list changed: a new list
            levels.last() = {ind, 1, ordered};
        any = true;
        if (!ordered)
            continue;
        const QString num = QString::number(levels.last().next++);
        if (num == m.captured(3))
            continue;
        const int at = int(m.capturedStart(3)), oldLen = int(m.capturedLength(3));
        d.lines[i].replace(at, oldLen, num);
        const int delta = int(num.size()) - oldLen;
        if (caretLine && *caretLine == i && *caretCol >= at + oldLen)
            *caretCol += delta;
        if (caretLine2 && *caretLine2 == i && *caretCol2 >= at + oldLen)
            *caretCol2 += delta;
    }
}

bool numberedOnPurpose(const Doc &d, int first, int last) // 1. 1. 1.
{
    QHash<int, int> previous;
    for (int i = first; i <= last; ++i) {
        const int n = numberOf(d.lines[i]);
        if (n < 0)
            continue;
        const int ind = indentOf(d.lines[i]);
        if (previous.contains(ind) && previous.value(ind) == n)
            return true;
        previous.insert(ind, n);
    }
    return false;
}

int firstNumber(const Doc &d, int first, int last)
{
    for (int i = first; i <= last; ++i)
        if (isItem(d.lines[i])) {
            const int n = numberOf(d.lines[i]);
            return n < 0 ? 1 : n;
        }
    return 1;
}

// --------------------------------------------------------------- tables

struct Table {
    int first = -1, last = -1; // lines
    QString prefix;            // indentation or a quote's "> "
    QVector<QStringList> rows; // the header first; the |---| line isn't in here
    QVector<QChar> align;      // ' ', 'l', 'c', 'r'
    int row = 0, col = 0;      // where the caret is
    bool valid() const { return first >= 0; }
};

// Cells of a row. A pipe inside [[Note|alias]] or written \| isn't a border.
QStringList splitRow(QString line, QVector<int> *starts = nullptr)
{
    QStringList out;
    int offset = 0;
    while (offset < line.size() && line[offset].isSpace())
        ++offset;
    if (offset < line.size() && line[offset] == QLatin1Char('|'))
        ++offset;
    int cellStart = offset;
    bool wiki = false;
    bool closed = false;
    for (int i = offset; i < line.size(); ++i) {
        closed = false;
        if (line[i] == QLatin1Char('\\')) {
            ++i;
        } else if (!wiki && line.mid(i, 2) == QLatin1String("[[")) {
            wiki = line.indexOf(QLatin1String("]]"), i) > 0;
            ++i;
        } else if (wiki && line.mid(i, 2) == QLatin1String("]]")) {
            wiki = false;
            ++i;
        } else if (!wiki && line[i] == QLatin1Char('|')) {
            out << line.mid(cellStart, i - cellStart).trimmed();
            if (starts)
                *starts << cellStart;
            cellStart = i + 1;
            closed = true;
        }
    }
    const QString rest = line.mid(cellStart).trimmed();
    if (!closed || !rest.isEmpty()) {
        if (!rest.isEmpty() || out.isEmpty()) {
            out << rest;
            if (starts)
                *starts << cellStart;
        }
    }
    return out;
}

bool isSeparator(const QString &line)
{
    static const QRegularExpression re(QStringLiteral("^\\s*\\|?\\s*:?-+:?\\s*(?:\\|\\s*:?-+:?\\s*)*\\|?\\s*$"));
    return line.contains(QLatin1Char('|')) && re.match(line).hasMatch();
}

Table findTable(const Doc &d, int pos)
{
    Table t;
    int line, col;
    d.locate(pos, line, col);
    static const QRegularExpression prefixRe(QStringLiteral("^\\s*(?:>\\s?)*"));
    auto body = [&d](int i) { return d.lines[i].mid(prefixRe.match(d.lines[i]).capturedLength()); };
    auto part = [&](int i) {
        return i >= 0 && i < d.lines.size() && !d.code[i] && body(i).contains(QLatin1Char('|'));
    };
    if (!part(line))
        return t;
    int a = line, b = line;
    while (part(a - 1))
        --a;
    while (part(b + 1))
        ++b;
    // the header is the line above the |---| line
    int sep = -1;
    for (int i = a + 1; i <= b && sep < 0; ++i)
        if (isSeparator(body(i)))
            sep = i;
    if (sep < 0 || line < sep - 1)
        return t;
    t.first = sep - 1;
    t.last = b;
    t.prefix = prefixRe.match(d.lines[t.first]).captured(0);
    for (const QString &c : splitRow(body(sep))) {
        const bool l = c.startsWith(QLatin1Char(':')), r = c.endsWith(QLatin1Char(':'));
        t.align << QLatin1Char(l && r ? 'c' : r ? 'r' : l ? 'l' : ' ');
    }
    int cols = int(t.align.size());
    for (int i = t.first; i <= b; ++i) {
        if (i == sep)
            continue;
        t.rows << splitRow(body(i));
        cols = int(qMax<qsizetype>(cols, t.rows.last().size()));
    }
    for (QStringList &r : t.rows)
        while (r.size() < cols)
            r << QString();
    while (t.align.size() < cols)
        t.align << QLatin1Char(' ');
    t.row = line <= sep ? 0 : line - sep;
    // which cell the caret is in
    QVector<int> starts;
    splitRow(body(line), &starts);
    const int inBody = col - int(prefixRe.match(d.lines[line]).capturedLength());
    for (int i = 0; i < starts.size(); ++i)
        if (inBody >= starts[i])
            t.col = i;
    t.col = qBound(0, t.col, cols - 1);
    return t;
}

// Writes the table with its columns lined up. Very long cells stick out
// rather than stretching every other row to their width.
QStringList formatTable(const Table &t)
{
    const int maxWidth = 40;
    const int cols = int(t.align.size());
    QVector<int> width(cols, 3);
    for (const QStringList &r : t.rows)
        for (int c = 0; c < cols; ++c)
            if (r[c].size() <= maxWidth)
                width[c] = qMax(width[c], int(r[c].size()));
    auto rowLine = [&](const QStringList &r) {
        QString s = t.prefix + QLatin1Char('|');
        for (int c = 0; c < cols; ++c) {
            const int pad = qMax(0, width[c] - int(r[c].size()));
            const int left = t.align[c] == QLatin1Char('r') ? pad : t.align[c] == QLatin1Char('c') ? pad / 2 : 0;
            s += QLatin1Char(' ') + QString(left, QLatin1Char(' ')) + r[c] + QString(pad - left, QLatin1Char(' '))
                 + QLatin1String(" |");
        }
        return s;
    };
    QStringList out;
    out << rowLine(t.rows.first());
    QString sep = t.prefix + QLatin1Char('|');
    for (int c = 0; c < cols; ++c) {
        const bool l = t.align[c] == QLatin1Char('l') || t.align[c] == QLatin1Char('c');
        const bool r = t.align[c] == QLatin1Char('r') || t.align[c] == QLatin1Char('c');
        sep += QLatin1Char(' ') + QString(l ? ":" : "") + QString(width[c] - (l ? 1 : 0) - (r ? 1 : 0), QLatin1Char('-'))
               + QString(r ? ":" : "") + QLatin1String(" |");
    }
    out << sep;
    for (int i = 1; i < t.rows.size(); ++i)
        out << rowLine(t.rows[i]);
    return out;
}

// Puts the table back and selects the cell at row, col
QVariantMap writeTable(const QString &text, Doc d, const Table &t, int row, int col)
{
    const QStringList out = formatTable(t);
    d.lines = d.lines.mid(0, t.first) + out + d.lines.mid(t.last + 1);
    row = qBound(0, row, int(t.rows.size()) - 1);
    col = qBound(0, col, int(t.align.size()) - 1);
    const int line = t.first + (row == 0 ? 0 : row + 1);
    QVector<int> starts;
    const QString body = d.lines[line].mid(t.prefix.size());
    splitRow(body, &starts);
    int at = int(t.prefix.size()) + starts.value(col) + 1;
    const QString cell = t.rows[row][col];
    if (!cell.isEmpty())
        at = int(d.lines[line].indexOf(cell, at));
    const int p = d.position(line, at);
    return change(text, d.text(), p, p + int(cell.size()));
}

} // namespace

// ================================================================= lists

QVariantMap TextTools::indent(const QString &text, int s, int e, bool outdent) const
{
    Doc d(text);
    int l1, c1, l2, c2;
    d.locate(s, l1, c1);
    d.locate(e, l2, c2);
    // a selection that ends right at the start of a line doesn't include it
    int last = l2 > l1 && c2 == 0 ? l2 - 1 : l2;
    const bool list = isItem(d.lines[l1]) && !d.code[l1];
    if (!list && l1 == l2 && !outdent)
        return {};

    int listFirst = 0, listLast = -1, start = 1;
    bool keepNumbers = true;
    if (list) {
        last = qMax(last, itemEnd(d, last)); // nested items come along
        listAround(d, l1, listFirst, listLast);
        listLast = qMax(listLast, last);
        start = firstNumber(d, listFirst, listLast);
        keepNumbers = numberedOnPurpose(d, listFirst, listLast);
        if (!outdent) {
            // at most one level below the item above, or it would become a code block
            int above = l1 - 1;
            while (above >= listFirst && (!isItem(d.lines[above]) || indentOf(d.lines[above]) > indentOf(d.lines[l1])))
                --above;
            if (above < listFirst || indentOf(d.lines[above]) < indentOf(d.lines[l1]))
                return {};
        }
    }
    for (int i = l1; i <= last; ++i) {
        QString &line = d.lines[i];
        int delta = 0;
        if (outdent) {
            int n = 0;
            if (line.startsWith(QLatin1Char('\t')))
                n = 1;
            else
                while (n < kIndent && n < line.size() && line[n] == QLatin1Char(' '))
                    ++n;
            line.remove(0, n);
            delta = -n;
        } else if (!isBlank(line)) {
            line.prepend(QString(kIndent, QLatin1Char(' ')));
            delta = kIndent;
        }
        if (i == l1)
            c1 = qMax(0, c1 + (c1 > 0 || l1 == l2 ? delta : 0));
        if (i == l2)
            c2 = qMax(0, c2 + delta);
    }
    if (list && !keepNumbers)
        renumberRange(d, listFirst, listLast, start, &l1, &c1, &l2, &c2);
    const QString now = d.text();
    if (now == text)
        return {};
    return change(text, now, d.position(l1, c1), d.position(l2, c2));
}

QVariantMap TextTools::moveLines(const QString &text, int s, int e, int dir) const
{
    Doc d(text);
    int l1, c1, l2, c2;
    d.locate(s, l1, c1);
    d.locate(e, l2, c2);
    int first = l1, last = l2 > l1 && c2 == 0 ? l2 - 1 : l2;
    const int count = int(d.lines.size());

    const Table t = findTable(d, s);
    const bool list = !t.valid() && isItem(d.lines[first]) && !d.code[first];
    int from, to; // the neighbouring lines to swap with
    if (t.valid()) {
        const int body = t.first + 2; // the header and |---| line stay put
        if (first < body || last > t.last)
            return {};
        from = to = dir < 0 ? first - 1 : last + 1;
        if (from < body || to > t.last)
            return {};
    } else {
        const int ind = indentOf(d.lines[first]);
        if (list)
            last = qMax(last, itemEnd(d, last));
        from = to = dir < 0 ? first - 1 : last + 1;
        if (from < 0 || to >= count)
            return {};
        if (list && !d.code[from]) {
            if (dir > 0) {
                if (isItem(d.lines[from]) && indentOf(d.lines[from]) == ind)
                    to = itemEnd(d, from);
            } else {
                // up past the whole item above, nested lines included
                int i = from;
                while (i >= 0 && !isBlank(d.lines[i]) && !d.code[i] && indentOf(d.lines[i]) > ind)
                    --i;
                if (i >= 0 && isItem(d.lines[i]) && indentOf(d.lines[i]) == ind) {
                    from = i;
                } else if (isItem(d.lines[to]) && indentOf(d.lines[to]) < ind) {
                    // first child, moving above its parent: only if there's an item to belong to
                    if (to == 0 || !isItem(d.lines[to - 1]) || indentOf(d.lines[to - 1]) + kIndent < ind)
                        return {};
                }
            }
        }
    }

    int a1 = 0, a2 = -1, b1 = 0, b2 = -1;
    const bool inList = list && listAround(d, first, a1, a2);
    const bool keep = !inList || numberedOnPurpose(d, a1, a2);
    const int start = inList ? firstNumber(d, a1, a2) : 1;

    const QStringList block = d.lines.mid(first, last - first + 1);
    const QStringList other = d.lines.mid(from, to - from + 1);
    const int lo = qMin(first, from);
    const QStringList swapped = dir < 0 ? block + other : other + block;
    for (int i = 0; i < swapped.size(); ++i)
        d.lines[lo + i] = swapped[i];
    const int shift = dir < 0 ? -int(other.size()) : int(other.size());
    l1 += shift;
    l2 += shift;
    if (!keep) {
        d = Doc(d.text());
        if (listAround(d, l1, b1, b2)) // the list it's in now
            renumberRange(d, b1, b2, a1 == b1 ? start : firstNumber(d, b1, b2), &l1, &c1, &l2, &c2);
        if (a1 != b1 && a1 < count && listAround(d, dir < 0 ? qMin(a1 + int(block.size()), count - 1) : a1, a1, a2) && a1 != b1)
            renumberRange(d, a1, a2, start, nullptr, nullptr);
    }
    if (l2 >= count) { // the selection ran to the start of the line after the block
        l2 = count - 1;
        c2 = int(d.lines[l2].size());
    }
    return change(text, d.text(), d.position(l1, c1), d.position(l2, c2));
}

QVariantMap TextTools::renumber(const QString &text, int pos) const
{
    Doc d(text);
    int line, col, a, b;
    d.locate(pos, line, col);
    if (numberOf(d.lines[line]) < 0 || !listAround(d, line, a, b) || numberedOnPurpose(d, a, qMax(a, line - 1)))
        return {};
    renumberRange(d, a, b, firstNumber(d, a, b), &line, &col);
    const QString now = d.text();
    if (now == text)
        return {};
    const int p = d.position(line, col);
    return change(text, now, p, p);
}

QVariantMap TextTools::insertRenumbered(const QString &text, int pos, const QString &what) const
{
    QString now = text;
    now.insert(pos, what);
    int at = pos + int(what.size());
    const QVariantMap r = renumber(now, at);
    if (!r.isEmpty()) {
        now.replace(r.value("start").toInt(), r.value("length").toInt(), r.value("replacement").toString());
        at = r.value("selStart").toInt();
    }
    return change(text, now, at, at);
}

QVariantList TextTools::calloutTypes() const
{
    QVariantList out;
    for (const Callouts::Type &t : Callouts::types())
        out << QVariantMap{{"name", t.name}, {"label", t.label}, {"color", t.color}, {"icon", t.icon}};
    return out;
}

static int calloutRange(const QStringList &lines, int line, Callouts::Range *out)
{
    const QVector<Callouts::Range> all = Callouts::find(lines);
    for (int i = 0; i < all.size(); ++i)
        if (line >= all[i].first && line <= all[i].last) {
            *out = all[i];
            return i;
        }
    return -1;
}

QString TextTools::calloutAt(const QString &text, int pos) const
{
    if (!text.contains(QLatin1String("[!")))
        return {};
    Callouts::Range r;
    return calloutRange(text.split(QLatin1Char('\n')), int(text.left(pos).count(QLatin1Char('\n'))), &r) < 0 ? QString()
                                                                                                         : r.header.type.name;
}

QVariantMap TextTools::setCallout(const QString &text, int s, int e, const QString &type) const
{
    QStringList lines = text.split(QLatin1Char('\n'));
    int first = int(text.left(s).count(QLatin1Char('\n')));
    int last = int(text.left(e).count(QLatin1Char('\n')));
    if (last > first && (e == 0 || text.at(e - 1) == QLatin1Char('\n')))
        --last; // selected up to the start of the next line
    const auto posOf = [&lines](int line) {
        int p = 0;
        for (int i = 0; i < line; ++i)
            p += int(lines[i].size()) + 1;
        return p;
    };

    Callouts::Range r;
    if (calloutRange(lines, first, &r) >= 0) {
        QString &head = lines[r.first];
        int delta;
        if (type.isEmpty()) {
            if (r.header.title.isEmpty()) {
                delta = -int(head.size()) - 1;
                lines.removeAt(r.first);
                if (r.last == r.first) // that was all of it
                    lines.insert(r.first, QString()), delta = -int(head.size());
            } else {
                delta = -(r.header.prefix - 2);
                head = QStringLiteral("> ") + r.header.title;
            }
        } else {
            delta = int(type.size()) - r.header.typeLength;
            head.replace(r.header.typeAt, r.header.typeLength, type);
        }
        const int at = qMax(0, s + delta);
        return change(text, lines.join(QLatin1Char('\n')), at, at);
    }
    if (type.isEmpty())
        return {};

    const QString head = QStringLiteral("> [!%1]").arg(type);
    if (s == e && lines[first].trimmed().isEmpty()) {
        // a new one, ready to type into
        QStringList add{head, QStringLiteral("> ")};
        // a callout starts and ends with a blank line, or it joins what's next to it
        if (first > 0 && !lines[first - 1].trimmed().isEmpty())
            add.prepend(QString());
        if (first + 1 < lines.size() && !lines[first + 1].trimmed().isEmpty())
            add.append(QString());
        lines.removeAt(first);
        for (int i = 0; i < add.size(); ++i)
            lines.insert(first + i, add[i]);
        const int body = first + int(add.indexOf(QStringLiteral("> ")));
        const int at = posOf(body) + 2;
        return change(text, lines.join(QLatin1Char('\n')), at, at);
    }
    // whole paragraphs that are quoted already stay as they are, inside the callout
    bool quoted = true;
    for (int i = first; i <= last; ++i)
        quoted = quoted && Callouts::isQuoteLine(lines[i]);
    if (quoted) {
        while (first > 0 && Callouts::isQuoteLine(lines[first - 1]))
            --first;
    } else {
        for (int i = first; i <= last; ++i)
            lines[i] = lines[i].isEmpty() ? QStringLiteral(">") : QStringLiteral("> ") + lines[i];
    }
    if (!quoted && last + 1 < lines.size() && !lines[last + 1].trimmed().isEmpty())
        lines.insert(last + 1, QString());
    lines.insert(first, head);
    if (first > 0 && !lines[first - 1].trimmed().isEmpty()) {
        lines.insert(first, QString());
        ++first;
    }
    // the caret at the end of what's in it
    int end = first;
    while (end + 1 < lines.size() && Callouts::isQuoteLine(lines[end + 1]))
        ++end;
    const int at = posOf(end) + int(lines[end].size());
    return change(text, lines.join(QLatin1Char('\n')), at, at);
}

namespace {
const QRegularExpression &taskLineRe()
{
    static const QRegularExpression re(QStringLiteral("^\\s*(?:>\\s?)*(?:[-*+]|\\d+[.)])\\s+\\[[ xX]\\](?=\\s|$)"));
    return re;
}
} // namespace

QVariantMap TextTools::taskAt(const QString &text, int pos) const
{
    const Doc d(text);
    int l, c;
    d.locate(pos, l, c);
    const auto m = taskLineRe().match(d.lines[l]);
    if (d.code[l] || !m.hasMatch())
        return {};
    const DueDate::Found f = DueDate::find(d.lines[l].mid(m.capturedEnd()));
    return {{"due", f.valid() ? f.date.toString(Qt::ISODate) : QString()}};
}

QVariantMap TextTools::setDue(const QString &text, int s, int e, const QString &iso) const
{
    Doc d(text);
    int l1, c1, l2, c2;
    d.locate(s, l1, c1);
    d.locate(e, l2, c2);
    const int last = l2 > l1 && c2 == 0 ? l2 - 1 : l2;
    const QDate date = QDate::fromString(iso, Qt::ISODate);
    for (int i = l1; i <= last; ++i) {
        const auto m = taskLineRe().match(d.lines[i]);
        if (d.code[i] || !m.hasMatch())
            continue;
        QString with = DueDate::with(d.lines[i].mid(m.capturedEnd()), date);
        if (with.isEmpty())
            with = QStringLiteral(" ");
        d.lines[i] = d.lines[i].left(m.capturedEnd()) + with;
    }
    const QString now = d.text();
    if (now == text)
        return {};
    if (l1 != last)
        return change(text, now, d.position(l1, 0), d.position(last, int(d.lines[last].size())));
    const int caret = d.position(l1, qMin(c1, int(d.lines[l1].size())));
    return change(text, now, caret, caret);
}

QVariantMap TextTools::toggleTasks(const QString &text, int s, int e) const
{
    Doc d(text);
    int l1, c1, l2, c2;
    d.locate(s, l1, c1);
    d.locate(e, l2, c2);
    const int last = l2 > l1 && c2 == 0 ? l2 - 1 : l2;
    static const QRegularExpression taskRe(QStringLiteral("^(\\s*(?:[-*+]|\\d+[.)])\\s+)\\[([ xX])\\](?=\\s|$)"));
    bool allTasks = true, allDone = true;
    for (int i = l1; i <= last; ++i) {
        if (isBlank(d.lines[i]) || d.code[i])
            continue;
        const auto m = taskRe.match(d.lines[i]);
        if (!m.hasMatch())
            allTasks = false;
        else if (m.captured(2) == QLatin1String(" "))
            allDone = false;
    }
    for (int i = l1; i <= last; ++i) {
        QString &line = d.lines[i];
        if (isBlank(line) || d.code[i])
            continue;
        const auto m = taskRe.match(line);
        if (m.hasMatch()) {
            if (allTasks)
                line[m.capturedStart(2)] = QLatin1Char(allDone ? ' ' : 'x');
            continue;
        }
        const auto im = itemRe().match(line);
        if (im.hasMatch()) {
            line.insert(im.capturedEnd(0), QLatin1String("[ ] "));
        } else {
            int at = 0;
            while (at < line.size() && line[at].isSpace())
                ++at;
            line.insert(at, QLatin1String("- [ ] "));
        }
    }
    const QString now = d.text();
    if (now == text)
        return {};
    // keep whole lines selected, so it can be pressed again
    return change(text, now, d.position(l1, 0), d.position(last, int(d.lines[last].size())));
}

// ================================================================ tables

QVariantMap TextTools::tableAt(const QString &text, int pos) const
{
    // quick way out: most lines aren't in a table
    const int ls = int(text.lastIndexOf(QLatin1Char('\n'), pos - 1)) + 1;
    int le = int(text.indexOf(QLatin1Char('\n'), pos));
    if (le < 0)
        le = int(text.size());
    if (pos == 0 ? !text.left(le).contains(QLatin1Char('|')) : !text.mid(ls, le - ls).contains(QLatin1Char('|')))
        return {};
    const Table t = findTable(Doc(text), pos);
    if (!t.valid())
        return {};
    return {{"row", t.row}, {"col", t.col}, {"rows", int(t.rows.size())}, {"cols", int(t.align.size())}};
}

QVariantMap TextTools::tableMove(const QString &text, int pos, const QString &op) const
{
    Doc d(text);
    Table t = findTable(d, pos);
    if (!t.valid())
        return {};
    const int cols = int(t.align.size());
    int row = t.row, col = t.col;
    if (op == QLatin1String("next")) {
        if (++col >= cols) {
            col = 0;
            ++row;
        }
    } else if (op == QLatin1String("prev")) {
        if (--col < 0) {
            if (row == 0) {
                col = 0;
            } else {
                col = cols - 1;
                --row;
            }
        }
    } else if (op == QLatin1String("down")) {
        // Enter in an empty last row: remove it and carry on below the table
        if (row == t.rows.size() - 1 && row > 0
            && std::all_of(t.rows[row].cbegin(), t.rows[row].cend(), [](const QString &c) { return c.isEmpty(); })) {
            t.rows.removeLast();
            const QStringList out = formatTable(t);
            const QStringList rest = d.lines.mid(t.last + 1);
            QStringList gap{QString()};
            if (rest.isEmpty() || !isBlank(rest.first()))
                gap << QString();
            d.lines = d.lines.mid(0, t.first) + out + gap + rest;
            // one blank line ends the table; the caret goes on the next
            const int line = qMin(t.first + int(out.size()) + 1, int(d.lines.size()) - 1);
            const int p = d.position(line, 0);
            return change(text, d.text(), p, p);
        }
        ++row;
    }
    if (row >= t.rows.size())
        t.rows << QStringList(QVector<QString>(cols));
    return writeTable(text, d, t, row, col);
}

QVariantMap TextTools::tableEdit(const QString &text, int pos, const QString &op) const
{
    Doc d(text);
    Table t = findTable(d, pos);
    if (!t.valid())
        return {};
    int row = t.row, col = t.col;
    const QStringList empty(QVector<QString>(t.align.size()));
    if (op == QLatin1String("rowBelow")) {
        t.rows.insert(++row, empty);
    } else if (op == QLatin1String("rowAbove")) {
        row = qMax(1, row); // nothing goes above the header
        t.rows.insert(row, empty);
    } else if (op == QLatin1String("deleteRow")) {
        if (row == 0)
            return {};
        t.rows.removeAt(row);
        row = qMin(row, int(t.rows.size()) - 1);
    } else if (op == QLatin1String("colLeft") || op == QLatin1String("colRight")) {
        if (op == QLatin1String("colRight"))
            ++col;
        for (QStringList &r : t.rows)
            r.insert(col, QString());
        t.align.insert(col, QLatin1Char(' '));
    } else if (op == QLatin1String("deleteCol")) {
        if (t.align.size() < 2)
            return {};
        for (QStringList &r : t.rows)
            r.removeAt(col);
        t.align.removeAt(col);
        col = qMin(col, int(t.align.size()) - 1);
    } else if (op.startsWith(QLatin1String("align"))) {
        t.align[col] = op == QLatin1String("alignRight") ? QLatin1Char('r')
                       : op == QLatin1String("alignCenter") ? QLatin1Char('c') : QLatin1Char('l');
    } else {
        return {};
    }
    return writeTable(text, d, t, row, col);
}

QVariantMap TextTools::insertTable(const QString &text, int s, int e, int rows, int cols) const
{
    Table t;
    t.first = 0;
    t.align = QVector<QChar>(cols, QLatin1Char(' '));
    QStringList head;
    for (int c = 0; c < cols; ++c)
        head << tr("Column %1").arg(c + 1);
    t.rows << head;
    for (int r = 0; r < rows; ++r)
        t.rows << QStringList(QVector<QString>(cols));
    const QString table = formatTable(t).join(QLatin1Char('\n'));
    // on lines of its own, with a blank line on either side
    const QString before = text.left(s), after = text.mid(e);
    QString pre, post;
    if (!before.isEmpty() && !before.endsWith(QLatin1String("\n\n")))
        pre = before.endsWith(QLatin1Char('\n')) ? QStringLiteral("\n") : QStringLiteral("\n\n");
    if (!after.startsWith(QLatin1String("\n\n")))
        post = after.isEmpty() || after.startsWith(QLatin1Char('\n')) ? QStringLiteral("\n") : QStringLiteral("\n\n");
    const int at = s + int(pre.size()) + 2;
    return {{"start", s}, {"length", e - s}, {"replacement", pre + table + post},
            {"selStart", at}, {"selEnd", at + int(head.first().size())}};
}

// ================================================================= paste

namespace {

struct Format {
    bool bold = false, italic = false, strike = false, code = false, mark = false;
    QString href;
    bool operator==(const Format &o) const
    {
        return bold == o.bold && italic == o.italic && strike == o.strike && code == o.code && mark == o.mark
               && href == o.href;
    }
};
struct Run {
    QString text;
    Format f;
    bool raw = false; // Markdown already (an image)
};

class HtmlReader
{
public:
    explicit HtmlReader(const QString &html) : m_html(html) {}

    QString convert()
    {
        const int n = int(m_html.size());
        int i = 0;
        while (i < n) {
            if (m_html[i] != QLatin1Char('<')) {
                int j = int(m_html.indexOf(QLatin1Char('<'), i));
                if (j < 0)
                    j = n;
                text(decode(m_html.mid(i, j - i)));
                i = j;
                continue;
            }
            if (m_html.mid(i, 4) == QLatin1String("<!--")) {
                const int j = int(m_html.indexOf(QLatin1String("-->"), i));
                i = j < 0 ? n : j + 3;
                continue;
            }
            static const QRegularExpression tagRe(
                QStringLiteral("<(/?)([a-zA-Z][a-zA-Z0-9:-]*)((?:\"[^\"]*\"|'[^']*'|[^'\">])*)>"));
            const auto m = tagRe.match(m_html, i, QRegularExpression::NormalMatch,
                                       QRegularExpression::AnchorAtOffsetMatchOption);
            if (!m.hasMatch()) {
                if (i + 1 < n && (m_html[i + 1] == QLatin1Char('!') || m_html[i + 1] == QLatin1Char('?'))) {
                    const int j = int(m_html.indexOf(QLatin1Char('>'), i));
                    i = j < 0 ? n : j + 1;
                } else {
                    text(QStringLiteral("<"));
                    ++i;
                }
                continue;
            }
            const QString name = m.captured(2).toLower();
            i = int(m.capturedEnd());
            static const QSet<QString> skip{"script", "style", "title", "noscript", "template", "svg", "head", "button"};
            if (skip.contains(name)) {
                if (m.captured(1).isEmpty() && !m.captured(3).endsWith(QLatin1Char('/'))) {
                    const int j = int(m_html.indexOf(QLatin1String("</") + name, i, Qt::CaseInsensitive));
                    const int k = j < 0 ? -1 : int(m_html.indexOf(QLatin1Char('>'), j));
                    if (k >= 0)
                        i = k + 1;
                }
                continue;
            }
            if (m.captured(1).isEmpty())
                open(name, attributes(m.captured(3)));
            else
                close(name);
        }
        while (!m_stack.isEmpty())
            pop();
        flush();
        return m_rich ? m_out.trimmed() : QString();
    }

private:
    struct Element {
        QString name;
        Format before;
    };
    struct List {
        bool ordered;
        int next;
    };

    static QHash<QString, QString> attributes(const QString &s)
    {
        static const QRegularExpression re(
            QStringLiteral("([a-zA-Z_:][-a-zA-Z0-9_:.]*)(?:\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)'|([^\\s\"'>]+)))?"));
        QHash<QString, QString> out;
        for (auto it = re.globalMatch(s); it.hasNext();) {
            const auto m = it.next();
            out.insert(m.captured(1).toLower(), decode(m.captured(2) + m.captured(3) + m.captured(4)));
        }
        return out;
    }

    static QString decode(const QString &s)
    {
        if (!s.contains(QLatin1Char('&')))
            return s;
        static const QHash<QString, uint> named{
            {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0},
            {"ndash", 0x2013}, {"mdash", 0x2014}, {"hellip", 0x2026}, {"lsquo", 0x2018}, {"rsquo", 0x2019},
            {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"laquo", 0xAB}, {"raquo", 0xBB}, {"bull", 0x2022},
            {"middot", 0xB7}, {"copy", 0xA9}, {"reg", 0xAE}, {"trade", 0x2122}, {"euro", 0x20AC},
            {"pound", 0xA3}, {"deg", 0xB0}, {"times", 0xD7}, {"divide", 0xF7}, {"plusmn", 0xB1},
            {"frac12", 0xBD}, {"rarr", 0x2192}, {"larr", 0x2190}, {"auml", 0xE4}, {"ouml", 0xF6},
            {"aring", 0xE5}, {"Auml", 0xC4}, {"Ouml", 0xD6}, {"Aring", 0xC5}, {"uuml", 0xFC}, {"Uuml", 0xDC},
            {"szlig", 0xDF}, {"eacute", 0xE9}, {"egrave", 0xE8}, {"ccedil", 0xE7}, {"ntilde", 0xF1},
            {"shy", 0xAD}, {"zwnj", 0x200C}, {"thinsp", 0x2009}, {"ensp", 0x2002}, {"emsp", 0x2003}};
        static const QRegularExpression re(QStringLiteral("&(?:#([xX][0-9a-fA-F]+|[0-9]+)|([a-zA-Z0-9]+));"));
        QString out;
        int last = 0;
        for (auto it = re.globalMatch(s); it.hasNext();) {
            const auto m = it.next();
            uint code = 0;
            if (const QString num = m.captured(1); !num.isEmpty())
                code = num[0].toLower() == QLatin1Char('x') ? num.mid(1).toUInt(nullptr, 16) : num.toUInt();
            else
                code = named.value(m.captured(2), 0);
            if (code == 0 || code > 0x10FFFF)
                continue;
            out += s.mid(last, m.capturedStart() - last);
            const char32_t c = code;
            out += QString::fromUcs4(&c, 1);
            last = int(m.capturedEnd());
        }
        return out + s.mid(last);
    }

    bool inside(const char *name) const
    {
        for (const Element &e : m_stack)
            if (e.name == QLatin1String(name))
                return true;
        return false;
    }

    static bool isBlock(const QString &n)
    {
        static const QSet<QString> blocks{"p", "div", "section", "article", "header", "footer", "main", "aside",
                                          "nav", "figure", "figcaption", "address", "dl", "dt", "dd", "details",
                                          "summary", "form", "fieldset", "body", "html"};
        return blocks.contains(n);
    }

    void text(QString s)
    {
        if (m_pre) {
            m_preText += s;
            return;
        }
        s.replace(QChar(0xAD), QString()); // soft hyphens
        static const QRegularExpression ws(QStringLiteral("[ \\t\\r\\n\\f\\x{A0}]+"));
        s.replace(ws, QStringLiteral(" "));
        if (s.isEmpty() || (m_tableDepth > 0 && !m_inCell))
            return;
        if (s == QLatin1String(" ") && m_runs.isEmpty())
            return;
        m_runs.append({s, m_f, false});
    }

    void open(const QString &n, const QHash<QString, QString> &a)
    {
        const QString style = QString(a.value(QStringLiteral("style"))).remove(QLatin1Char(' ')).toLower();
        const QString cls = a.value(QStringLiteral("class"));
        if (n == QLatin1String("br")) {
            if (m_pre)
                m_preText += QLatin1Char('\n');
            else if (!m_runs.isEmpty())
                m_runs.append({QStringLiteral("\n"), m_f, false});
            return;
        }
        if (n == QLatin1String("hr")) {
            flush();
            block(QStringLiteral("---"), false);
            m_rich = true;
            return;
        }
        if (n == QLatin1String("img")) {
            const QString src = a.value(QStringLiteral("src"));
            if (src.startsWith(QLatin1String("http")) && !m_pre) {
                QString alt = a.value(QStringLiteral("alt"));
                alt.remove(QRegularExpression(QStringLiteral("[\\[\\]\\n]")));
                m_runs.append({QStringLiteral("![%1](%2)").arg(alt, url(src)), m_f, true});
                m_rich = true;
            }
            return;
        }
        if (n == QLatin1String("input")) {
            if (a.value(QStringLiteral("type")).toLower() == QLatin1String("checkbox") && !m_lists.isEmpty()) {
                m_task = a.contains(QStringLiteral("checked")) ? QStringLiteral("[x] ") : QStringLiteral("[ ] ");
                m_rich = true;
            }
            return;
        }
        static const QSet<QString> voids{"meta", "link", "wbr", "col", "area", "base", "source", "track", "embed", "param"};
        if (voids.contains(n))
            return;

        // tags HTML lets people leave open
        if (n == QLatin1String("li"))
            closeUpTo({"li"}, {"ul", "ol"});
        else if (n == QLatin1String("td") || n == QLatin1String("th"))
            closeUpTo({"td", "th"}, {"tr", "table"});
        else if (n == QLatin1String("tr"))
            closeUpTo({"tr"}, {"table"});
        else if (n == QLatin1String("p") || isBlock(n) || n == QLatin1String("ul") || n == QLatin1String("ol"))
            closeUpTo({"p"}, {"li", "td", "th", "blockquote", "div", "table"});

        m_stack.append({n, m_f});
        if (!m_pre) { // colours in highlighted code aren't formatting
            static const QRegularExpression weight(QStringLiteral("font-weight:(bold|bolder|normal|lighter|\\d+)"));
            const auto wm = weight.match(style);
            if (n == QLatin1String("b") || n == QLatin1String("strong"))
                m_f.bold = true;
            if (wm.hasMatch()) { // <b style="font-weight:normal"> wraps whole Google Docs pastes
                const QString w = wm.captured(1);
                m_f.bold = w.startsWith(QLatin1String("bold")) || w.toInt() >= 600;
            }
            if (n == QLatin1String("em") || n == QLatin1String("i") || n == QLatin1String("cite")
                || style.contains(QLatin1String("font-style:italic")))
                m_f.italic = true;
            else if (style.contains(QLatin1String("font-style:normal")))
                m_f.italic = false;
            if (n == QLatin1String("del") || n == QLatin1String("s") || n == QLatin1String("strike")
                || style.contains(QLatin1String("line-through")))
                m_f.strike = true;
            if (n == QLatin1String("mark"))
                m_f.mark = true;
            if (n == QLatin1String("code") || n == QLatin1String("kbd") || n == QLatin1String("samp")
                || n == QLatin1String("tt"))
                m_f.code = true;
            if (n == QLatin1String("a")) {
                const QString href = a.value(QStringLiteral("href")).trimmed();
                static const QRegularExpression ok(QStringLiteral("^(https?|mailto|wiki):"), QRegularExpression::CaseInsensitiveOption);
                m_f.href = ok.match(href).hasMatch() ? href : QString();
            }
        }
        static const QRegularExpression langRe(QStringLiteral("(?:language|lang|highlight-source)-([\\w+#-]+)"));
        if (const auto lm = langRe.match(cls); lm.hasMatch())
            m_lang = lm.captured(1);

        if (n == QLatin1String("ul") || n == QLatin1String("ol")) {
            if (!m_inCell) {
                flush();
                const int start = a.value(QStringLiteral("start"), QStringLiteral("1")).toInt();
                m_lists.append({n == QLatin1String("ol"), qMax(0, start)});
            }
        } else if (n == QLatin1String("li")) {
            if (m_inCell) {
                space();
            } else {
                flush();
                if (m_lists.isEmpty())
                    m_lists.append({false, 1});
                m_newItem = true;
                m_task.clear();
            }
        } else if (n == QLatin1String("blockquote")) {
            flush();
            ++m_quote;
        } else if (n == QLatin1String("pre")) {
            flush();
            m_pre = true;
            m_preText.clear();
        } else if (n == QLatin1String("table")) {
            if (m_tableDepth++ == 0) {
                flush();
                m_rows.clear();
            }
        } else if (n == QLatin1String("tr")) {
            if (m_tableDepth == 1)
                m_rows.append(QStringList());
        } else if (n == QLatin1String("td") || n == QLatin1String("th")) {
            if (m_tableDepth == 1) {
                if (m_rows.isEmpty())
                    m_rows.append(QStringList());
                m_runs.clear();
                m_inCell = true;
                m_f = Format(); // a header row is bold already
                m_header = n == QLatin1String("th");
            }
        } else if (n.size() == 2 && n[0] == QLatin1Char('h') && n[1] >= QLatin1Char('1') && n[1] <= QLatin1Char('6')) {
            if (!m_inCell) {
                flush();
                m_heading = n[1].digitValue();
            }
        } else if (isBlock(n)) {
            if (m_pre) {
                if (!m_preText.isEmpty() && !m_preText.endsWith(QLatin1Char('\n')))
                    m_preText += QLatin1Char('\n');
            } else if (m_inCell) {
                space();
            } else {
                flush();
            }
        }
    }

    void close(const QString &n)
    {
        int at = -1;
        for (int i = int(m_stack.size()) - 1; i >= 0; --i)
            if (m_stack[i].name == n) {
                at = i;
                break;
            }
        if (at < 0)
            return;
        while (m_stack.size() > at)
            pop();
    }

    void closeUpTo(const QSet<QString> &names, const QSet<QString> &stop)
    {
        for (int i = int(m_stack.size()) - 1; i >= 0; --i) {
            if (stop.contains(m_stack[i].name))
                return;
            if (names.contains(m_stack[i].name)) {
                while (m_stack.size() > i)
                    pop();
                return;
            }
        }
    }

    void pop()
    {
        const Element e = m_stack.takeLast();
        const QString &n = e.name;
        if (n == QLatin1String("pre")) {
            m_pre = false;
            QString code = m_preText;
            m_preText.clear();
            while (code.endsWith(QLatin1Char('\n')))
                code.chop(1);
            if (code.startsWith(QLatin1Char('\n')))
                code.remove(0, 1);
            code.replace(QChar(0xA0), QLatin1Char(' '));
            if (!code.trimmed().isEmpty()) {
                if (m_inCell) {
                    m_runs.append({code.simplified(), Format(), false});
                } else {
                    QString fence = QStringLiteral("```");
                    while (code.contains(fence))
                        fence += QLatin1Char('`');
                    block(fence + m_lang + QLatin1Char('\n') + code + QLatin1Char('\n') + fence, false);
                    if (code.contains(QLatin1Char('\n'))) // one line of code pastes as it is
                        m_rich = true;
                }
            }
            m_lang.clear();
        } else if (n == QLatin1String("li")) {
            if (!m_inCell) {
                flush();
                m_newItem = false;
            }
        } else if (n == QLatin1String("ul") || n == QLatin1String("ol")) {
            if (!m_inCell) {
                flush();
                if (!m_lists.isEmpty())
                    m_lists.removeLast();
            }
        } else if (n == QLatin1String("blockquote")) {
            flush();
            m_quote = qMax(0, m_quote - 1);
        } else if (n == QLatin1String("td") || n == QLatin1String("th")) {
            if (m_tableDepth == 1 && m_inCell) {
                QString cell = render().simplified();
                cell.replace(QLatin1Char('|'), QLatin1String("\\|"));
                m_rows.last() << cell;
                m_runs.clear();
                m_inCell = false;
            }
        } else if (n == QLatin1String("table")) {
            if (--m_tableDepth == 0)
                endTable();
        } else if (n.size() == 2 && n[0] == QLatin1Char('h') && n[1].isDigit()) {
            if (!m_inCell) {
                flush();
                m_heading = 0;
            }
        } else if (isBlock(n)) {
            if (m_pre) {
                if (!m_preText.endsWith(QLatin1Char('\n')))
                    m_preText += QLatin1Char('\n');
            } else if (m_inCell) {
                space();
            } else {
                flush();
            }
        }
        m_f = e.before;
    }

    void space()
    {
        if (!m_runs.isEmpty())
            m_runs.append({QStringLiteral(" "), Format(), false});
    }

    void endTable()
    {
        Table t;
        t.first = 0;
        int cols = 0;
        for (const QStringList &r : std::as_const(m_rows))
            cols = int(qMax<qsizetype>(cols, r.size()));
        if (cols == 0)
            return;
        if (cols == 1) { // a table used for layout
            for (const QStringList &r : std::as_const(m_rows))
                if (!r.isEmpty() && !r.first().isEmpty())
                    block(r.first(), false);
            return;
        }
        for (QStringList r : std::as_const(m_rows)) {
            if (r.isEmpty())
                continue;
            while (r.size() < cols)
                r << QString();
            t.rows << r;
        }
        t.align = QVector<QChar>(cols, QLatin1Char(' '));
        block(formatTable(t).join(QLatin1Char('\n')), false);
        m_rich = true;
    }

    static QString url(QString u)
    {
        return u.replace(QLatin1Char(' '), QLatin1String("%20")).replace(QLatin1Char('('), QLatin1String("%28"))
            .replace(QLatin1Char(')'), QLatin1String("%29"));
    }

    // text that would read as Markdown but isn't meant to
    static QString escape(QString s)
    {
        static const QRegularExpression special(QStringLiteral("([*`]|<(?=[a-zA-Z/!]))"));
        return s.replace(special, QStringLiteral("\\\\1"));
    }

    // the current block's runs as Markdown
    QString render()
    {
        // join neighbours with the same format
        QVector<Run> runs;
        for (const Run &r : std::as_const(m_runs)) {
            if (!runs.isEmpty() && !r.raw && !runs.last().raw && runs.last().f == r.f)
                runs.last().text += r.text;
            else
                runs << r;
        }
        QString out;
        for (int i = 0; i < runs.size();) {
            const QString href = runs[i].f.href;
            QString inner, plain;
            for (; i < runs.size() && runs[i].f.href == href; ++i) {
                inner += styled(runs[i]);
                plain += runs[i].raw ? QString() : runs[i].text;
            }
            if (href.isEmpty() || inner.trimmed().isEmpty()) {
                out += inner;
                continue;
            }
            m_rich = true;
            // spaces around the link text go outside it
            const QString core = inner.trimmed();
            const int lead = int(inner.indexOf(core));
            out += inner.left(lead).isEmpty() ? QString() : QStringLiteral(" ");
            if (href.startsWith(QLatin1String("wiki:"))) { // copied from Muistio's own reading view
                const QString target = QUrl::fromPercentEncoding(href.mid(5).toUtf8());
                out += target == plain.trimmed() ? QStringLiteral("[[%1]]").arg(target)
                                                 : QStringLiteral("[[%1|%2]]").arg(target, plain.trimmed());
            } else if (plain.trimmed() == href) {
                out += href;
            } else {
                QString label = core;
                label.replace(QLatin1Char('\n'), QLatin1Char(' '));
                out += QStringLiteral("[") + label + QStringLiteral("](") + url(href) + QLatin1Char(')');
            }
            if (lead + core.size() < inner.size())
                out += QLatin1Char(' ');
        }
        static const QRegularExpression spaces(QStringLiteral(" {2,}")), nl(QStringLiteral(" *\\n *"));
        out.replace(spaces, QStringLiteral(" "));
        out.replace(nl, QStringLiteral("\n"));
        return out.trimmed();
    }

    QString styled(const Run &r)
    {
        if (r.raw)
            return r.text;
        const QString core = r.text.trimmed();
        if (core.isEmpty())
            return r.text;
        const int lead = int(r.text.indexOf(core));
        const QString before = r.text.left(lead), after = r.text.mid(lead + core.size());
        QString s = r.f.code ? core : escape(core);
        if (r.f.code) {
            s = core.contains(QLatin1Char('`')) ? QStringLiteral("`` ") + core + QStringLiteral(" ``")
                                                : QLatin1Char('`') + core + QLatin1Char('`');
            m_rich = true;
        }
        QString mark;
        if (r.f.bold && m_heading == 0 && !(m_inCell && m_header))
            mark += QLatin1String("**");
        if (r.f.italic)
            mark += QLatin1Char('*');
        if (r.f.strike)
            mark += QLatin1String("~~");
        if (r.f.mark)
            mark += QLatin1String("==");
        if (!mark.isEmpty()) {
            m_rich = true;
            QString end = mark;
            std::reverse(end.begin(), end.end());
            // markers don't span line breaks
            QStringList parts = s.split(QLatin1Char('\n'));
            for (QString &p : parts)
                if (!p.trimmed().isEmpty())
                    p = mark + p.trimmed() + end;
            s = parts.join(QLatin1Char('\n'));
        }
        return before + s + after;
    }

    void flush()
    {
        QString s = render();
        m_runs.clear();
        if (s.isEmpty())
            return;
        if (m_heading > 0) {
            s = QString(m_heading, QLatin1Char('#')) + QLatin1Char(' ') + s.replace(QLatin1Char('\n'), QLatin1Char(' '));
            m_rich = true;
        } else {
            // a paragraph that happens to start like a list or heading
            static const QRegularExpression lead(QStringLiteral("^(#{1,6} |> ?|[-+] |\\d+(?=[.)] ))"));
            const auto m = lead.match(s);
            if (m.hasMatch() && !(m_newItem && !m_lists.isEmpty()))
                s.insert(s[0].isDigit() ? int(m.capturedEnd()) : 0, QLatin1Char('\\'));
        }
        block(s, true);
    }

    // adds a block, with its list and quote prefixes
    void block(const QString &s, bool)
    {
        QString first, rest;
        const bool item = !m_lists.isEmpty();
        if (item) {
            const QString ind((int(m_lists.size()) - 1) * kIndent, QLatin1Char(' '));
            rest = ind + QString(kIndent, QLatin1Char(' '));
            if (m_newItem) {
                List &l = m_lists.last();
                first = ind + (l.ordered ? QString::number(l.next++) + QLatin1String(". ") : QStringLiteral("- ")) + m_task;
                m_task.clear();
                m_newItem = false;
                m_rich = true;
            } else {
                first = rest;
            }
        }
        const QString quote = QString(QLatin1String("> ")).repeated(m_quote);
        if (m_quote > 0)
            m_rich = true;
        QStringList lines = s.split(QLatin1Char('\n'));
        for (int i = 0; i < lines.size(); ++i)
            lines[i] = quote + (i == 0 ? first : rest) + lines[i];
        // list items sit together, everything else gets a blank line between
        if (!m_out.isEmpty()) {
            if (item && m_lastItem && m_quote == m_lastQuote)
                m_out += QLatin1Char('\n');
            else if (m_quote > 0 && m_lastQuote > 0)
                m_out += QLatin1Char('\n') + quote.trimmed() + QLatin1Char('\n');
            else
                m_out += QLatin1String("\n\n");
        }
        m_out += lines.join(QLatin1Char('\n'));
        m_lastItem = item;
        m_lastQuote = m_quote;
    }

    QString m_html;
    QString m_out;
    bool m_rich = false; // there's formatting worth keeping
    QVector<Element> m_stack;
    Format m_f;
    QVector<Run> m_runs;
    QVector<List> m_lists;
    bool m_newItem = false;
    QString m_task;
    int m_quote = 0;
    int m_heading = 0;
    bool m_pre = false;
    QString m_preText;
    QString m_lang;
    int m_tableDepth = 0;
    bool m_inCell = false;
    bool m_header = false;
    QVector<QStringList> m_rows;
    bool m_lastItem = false;
    int m_lastQuote = 0;
};

} // namespace

QString TextTools::htmlToMarkdown(const QString &html)
{
    return HtmlReader(html).convert();
}

QVariantMap TextTools::smartPasteFrom(const QString &text, int s, int e, const QString &plain, const QString &html)
{
    const Doc d(text);
    int line, col;
    d.locate(s, line, col);
    if (d.code[line])
        return {}; // code stays exactly as copied

    auto insert = [&](const QString &t) {
        const int end = s + int(t.size());
        return QVariantMap{{"start", s}, {"length", e - s}, {"replacement", t}, {"selStart", end}, {"selEnd", end}};
    };
    static const QRegularExpression urlRe(QStringLiteral("^(?:https?://|mailto:)\\S+$"),
                                          QRegularExpression::CaseInsensitiveOption);
    const QString p = plain.trimmed();
    if (urlRe.match(p).hasMatch()) {
        // a link over selected words: make them the link's text
        const QString sel = text.mid(s, e - s);
        const QString core = sel.trimmed();
        if (core.isEmpty() || sel.contains(QLatin1Char('\n')) || urlRe.match(core).hasMatch()
            || core.contains(QLatin1String("](")) || core.contains(QLatin1String("[[")))
            return {};
        const int lead = int(sel.indexOf(core));
        QString u = p;
        u.replace(QLatin1Char('('), QLatin1String("%28")).replace(QLatin1Char(')'), QLatin1String("%29"));
        return insert(sel.left(lead) + QLatin1Char('[') + core + QLatin1String("](") + u + QLatin1Char(')')
                      + sel.mid(lead + core.size()));
    }
    if (html.isEmpty())
        return {};
    QString md = htmlToMarkdown(html);
    if (md.isEmpty() || md == p)
        return {};
    // blocks need lines of their own
    static const QRegularExpression blockRe(QStringLiteral("^(?:#{1,6} |> |[-*+] |\\d+\\. |```|\\||---$)"));
    const bool startsBlock = blockRe.match(md).hasMatch();
    const QString before = d.lines[line].left(col);
    if (md.contains(QLatin1Char('\n')) || startsBlock) {
        static const QRegularExpression emptyItem(QStringLiteral("^\\s*(?:[-*+]|\\d+[.)])\\s+(?:\\[[ xX]\\]\\s*)?$"));
        const auto im = itemRe().match(md);
        if (emptyItem.match(before).hasMatch() && im.hasMatch()) {
            md.remove(0, im.capturedLength(0)); // the bullet is already there
            static const QRegularExpression boxRe(QStringLiteral("^\\[[ xX]\\] "));
            if (before.contains(QLatin1Char('[')) && boxRe.match(md).hasMatch())
                md.remove(0, 4);
        } else if (startsBlock && !isBlank(before)) {
            md.prepend(isItem(before) && im.hasMatch() ? QStringLiteral("\n") : QStringLiteral("\n\n"));
        }
        const int le = int(text.indexOf(QLatin1Char('\n'), e));
        if (!isBlank(text.mid(e, (le < 0 ? int(text.size()) : le) - e)))
            md += QLatin1String("\n\n");
    }
    return insert(md);
}

QVariantMap TextTools::smartPaste(const QString &text, int s, int e) const
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    if (!mime)
        return {};
    // code editors put coloured HTML on the clipboard: the plain text is what's wanted
    for (const QString &f : mime->formats())
        if (f.contains(QLatin1String("vscode"), Qt::CaseInsensitive))
            return smartPasteFrom(text, s, e, mime->text(), QString());
    return smartPasteFrom(text, s, e, mime->text(), mime->hasHtml() ? mime->html() : QString());
}
