#include "callouts.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>

namespace Callouts {

static QString tr(const char *s) { return QCoreApplication::translate("Callouts", s); }

const QVector<Type> &types()
{
    static const QVector<Type> all{
        {QStringLiteral("note"), tr("Note"), QStringLiteral("blue"), QStringLiteral("pencil")},
        {QStringLiteral("info"), tr("Info"), QStringLiteral("blue"), QStringLiteral("info")},
        {QStringLiteral("tip"), tr("Tip"), QStringLiteral("cyan"), QStringLiteral("bulb")},
        {QStringLiteral("important"), tr("Important"), QStringLiteral("purple"), QStringLiteral("important")},
        {QStringLiteral("success"), tr("Success"), QStringLiteral("green"), QStringLiteral("check")},
        {QStringLiteral("question"), tr("Question"), QStringLiteral("yellow"), QStringLiteral("help")},
        {QStringLiteral("warning"), tr("Warning"), QStringLiteral("orange"), QStringLiteral("warning")},
        {QStringLiteral("danger"), tr("Danger"), QStringLiteral("red"), QStringLiteral("zap")},
        {QStringLiteral("failure"), tr("Failure"), QStringLiteral("red"), QStringLiteral("close")},
        {QStringLiteral("bug"), tr("Bug"), QStringLiteral("red"), QStringLiteral("bug")},
        {QStringLiteral("todo"), tr("To do"), QStringLiteral("blue"), QStringLiteral("task")},
        {QStringLiteral("example"), tr("Example"), QStringLiteral("purple"), QStringLiteral("list")},
        {QStringLiteral("abstract"), tr("Summary"), QStringLiteral("cyan"), QStringLiteral("template")},
        {QStringLiteral("quote"), tr("Quote"), QStringLiteral("fgDim"), QStringLiteral("quote")},
    };
    return all;
}

Type find(const QString &name)
{
    // the other names Obsidian and GitHub have for them, with a label of their own
    static const QHash<QString, QString> aliases{
        {QStringLiteral("summary"), QStringLiteral("abstract")}, {QStringLiteral("tldr"), QStringLiteral("abstract")},
        {QStringLiteral("hint"), QStringLiteral("tip")}, {QStringLiteral("check"), QStringLiteral("success")},
        {QStringLiteral("done"), QStringLiteral("success")}, {QStringLiteral("help"), QStringLiteral("question")},
        {QStringLiteral("faq"), QStringLiteral("question")}, {QStringLiteral("caution"), QStringLiteral("warning")},
        {QStringLiteral("attention"), QStringLiteral("warning")}, {QStringLiteral("fail"), QStringLiteral("failure")},
        {QStringLiteral("missing"), QStringLiteral("failure")}, {QStringLiteral("error"), QStringLiteral("danger")},
        {QStringLiteral("cite"), QStringLiteral("quote")}};
    const QString key = name.trimmed().toLower();
    const QString real = aliases.value(key, key);
    for (const Type &t : types()) {
        if (t.name != real)
            continue;
        Type out = t;
        if (real != key && !key.isEmpty())
            out.label = key == QLatin1String("faq") ? QStringLiteral("FAQ") : key == QLatin1String("tldr")
                    ? QStringLiteral("TL;DR") : key.at(0).toUpper() + key.mid(1);
        return out;
    }
    Type out = types().first();
    if (!key.isEmpty())
        out.label = key.at(0).toUpper() + key.mid(1);
    return out;
}

Header parse(const QString &line)
{
    static const QRegularExpression re(
        QStringLiteral("^ {0,3}>\\s?\\s*\\[!([\\p{L}\\p{N}][\\p{L}\\p{N} _-]*)\\]([+-]?)(?:\\s+|$)(.*)$"));
    Header h;
    if (!line.contains(QLatin1String("[!")))
        return h;
    const auto m = re.match(line);
    if (!m.hasMatch())
        return h;
    h.valid = true;
    h.typeAt = int(m.capturedStart(1));
    h.typeLength = int(m.capturedLength(1));
    h.type = find(m.captured(1));
    if (!m.captured(2).isEmpty())
        h.fold = m.captured(2).at(0);
    h.prefix = int(m.capturedStart(3));
    h.title = m.captured(3).trimmed();
    return h;
}

bool isQuoteLine(const QString &line)
{
    int i = 0;
    while (i < line.size() && i < 3 && line.at(i) == QLatin1Char(' '))
        ++i;
    return i < line.size() && line.at(i) == QLatin1Char('>');
}

QString unquoted(const QString &line)
{
    const int at = int(line.indexOf(QLatin1Char('>')));
    if (at < 0)
        return line;
    return line.mid(at + (line.mid(at + 1, 1) == QLatin1String(" ") ? 2 : 1));
}

QVector<Range> find(const QStringList &lines)
{
    static const QRegularExpression fenceRe(QStringLiteral("^\\s*(```|~~~)"));
    QVector<Range> out;
    QHash<QString, int> seen;
    int i = 0;
    if (!lines.isEmpty() && lines.first().trimmed() == QLatin1String("---"))
        for (int j = 1; j < lines.size(); ++j)
            if (lines[j].trimmed() == QLatin1String("---") || lines[j].trimmed() == QLatin1String("...")) {
                i = j + 1;
                break;
            }
    bool inFence = false;
    for (; i < lines.size(); ++i) {
        if (fenceRe.match(lines[i]).hasMatch()) {
            inFence = !inFence;
            continue;
        }
        if (inFence || !isQuoteLine(lines[i]))
            continue;
        Range r;
        r.first = r.last = i;
        while (r.last + 1 < lines.size() && isQuoteLine(lines[r.last + 1]))
            ++r.last;
        i = r.last;
        r.header = parse(lines[r.first]);
        if (!r.header.valid)
            continue;
        const QString name = r.header.title.isEmpty() ? r.header.type.name : r.header.title;
        r.key = QLatin1Char('!') + name + QLatin1Char('|') + QString::number(seen[name]++);
        out << r;
    }
    return out;
}

} // namespace Callouts
