#include "search.h"

namespace Search {

namespace {

QString unquote(QString v)
{
    if (v.size() >= 2 && v.startsWith(QLatin1Char('"')) && v.endsWith(QLatin1Char('"')))
        v = v.mid(1, v.size() - 2);
    return v;
}

QString expand(const QString &rep, const QRegularExpressionMatch &m)
{
    QString out;
    out.reserve(rep.size());
    for (int i = 0; i < rep.size(); ++i) {
        const QChar c = rep.at(i);
        if ((c == QLatin1Char('$') || c == QLatin1Char('\\')) && i + 1 < rep.size()) {
            const QChar n = rep.at(i + 1);
            if (n.isDigit()) {
                // up to two digits, if that group exists
                int group = n.digitValue();
                int used = 1;
                if (i + 2 < rep.size() && rep.at(i + 2).isDigit()) {
                    const int two = group * 10 + rep.at(i + 2).digitValue();
                    if (two <= m.lastCapturedIndex()) {
                        group = two;
                        used = 2;
                    }
                }
                out += m.captured(group);
                i += used;
                continue;
            }
            if (c == QLatin1Char('$') && n == QLatin1Char('&')) {
                out += m.captured(0);
                ++i;
                continue;
            }
            if (n == c) { // $$ or \\ for a literal
                out += c;
                ++i;
                continue;
            }
            if (c == QLatin1Char('\\') && n == QLatin1Char('n')) {
                out += QLatin1Char('\n');
                ++i;
                continue;
            }
            if (c == QLatin1Char('\\') && n == QLatin1Char('t')) {
                out += QLatin1Char('\t');
                ++i;
                continue;
            }
        }
        out += c;
    }
    return out;
}

} // namespace

Query parse(const QString &query, const Options &opts, bool withFilters)
{
    Query q;
    QString rest = query;
    if (withFilters) {
        static const QRegularExpression filterRe(
            QStringLiteral("(?:^|\\s)(tag|path|file):(\"[^\"]*\"|\\S*)"),
            QRegularExpression::CaseInsensitiveOption);
        QString kept;
        int last = 0;
        auto it = filterRe.globalMatch(rest);
        while (it.hasNext()) {
            const auto m = it.next();
            kept += rest.mid(last, m.capturedStart() - last);
            last = m.capturedEnd();
            QString value = unquote(m.captured(2)).trimmed().toLower();
            const QString kind = m.captured(1).toLower();
            if (kind == QLatin1String("tag")) {
                if (value.startsWith(QLatin1Char('#')))
                    value.remove(0, 1);
                if (!value.isEmpty())
                    q.tags << value;
            } else if (kind == QLatin1String("path")) {
                while (value.endsWith(QLatin1Char('/')))
                    value.chop(1);
                if (!value.isEmpty())
                    q.paths << value;
            } else if (!value.isEmpty()) {
                q.files << value;
            }
        }
        kept += rest.mid(last);
        rest = kept;
    }

    q.text = rest.trimmed();
    q.regex = opts.regex;
    if (!opts.regex)
        q.text = unquote(q.text);
    if (q.text.isEmpty())
        return q;

    QString pattern = opts.regex ? q.text : QRegularExpression::escape(q.text);
    if (opts.wholeWord)
        pattern = QStringLiteral("(?<![\\p{L}\\p{N}_])(?:%1)(?![\\p{L}\\p{N}_])").arg(pattern);
    QRegularExpression::PatternOptions po = QRegularExpression::UseUnicodePropertiesOption;
    if (!opts.caseSensitive)
        po |= QRegularExpression::CaseInsensitiveOption;
    if (opts.regex)
        po |= QRegularExpression::MultilineOption; // ^ and $ match at line ends
    q.re = QRegularExpression(pattern, po);
    if (!q.re.isValid())
        q.error = q.re.errorString();
    return q;
}

bool passesFilters(const Query &q, const QString &name, const QString &relativeFolder, const QStringList &tags)
{
    const QString n = name.toLower();
    for (const QString &f : q.files)
        if (!n.contains(f))
            return false;
    const QString folder = relativeFolder.toLower();
    for (const QString &p : q.paths)
        if (!folder.contains(p)) // "path:linux" finds Projects/Linux too
            return false;
    for (const QString &t : q.tags) {
        bool has = false;
        for (const QString &tag : tags) {
            const QString l = tag.toLower();
            if (l == t || l.startsWith(t + QLatin1Char('/'))) {
                has = true;
                break;
            }
        }
        if (!has)
            return false;
    }
    return true;
}

QVector<Match> findAll(const QString &text, const Query &q, const QString *replacement, int limit)
{
    QVector<Match> out;
    if (!q.hasText() || !q.error.isEmpty())
        return out;
    auto it = q.re.globalMatch(text);
    while (it.hasNext()) {
        const auto m = it.next();
        if (m.capturedLength() == 0)
            continue; // e.g. "a*": nothing to show or replace
        Match hit;
        hit.start = int(m.capturedStart());
        hit.length = int(m.capturedLength());
        if (replacement)
            hit.replacement = q.regex ? expand(*replacement, m) : *replacement;
        out << hit;
        if (limit > 0 && out.size() >= limit)
            break;
    }
    return out;
}

QString applyReplacements(const QString &text, const QVector<Match> &matches)
{
    QString out;
    out.reserve(text.size());
    int last = 0;
    for (const Match &m : matches) {
        out += QStringView(text).mid(last, m.start - last);
        out += m.replacement;
        last = m.start + m.length;
    }
    out += QStringView(text).mid(last);
    return out;
}

} // namespace Search
