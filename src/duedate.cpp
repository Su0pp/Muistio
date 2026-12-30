#include "duedate.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>
#include <QStringList>

namespace DueDate {

namespace {

QString tr(const char *s) { return QCoreApplication::translate("DueDate", s); }

QString bare(QString s) // locale names like "ma." or "jan."
{
    s = s.toLower();
    while (s.endsWith(QLatin1Char('.')))
        s.chop(1);
    return s;
}

// full names, and short ones of at least three letters, in English and the user's language
int nameIndex(const QString &word, int count, QString (*name)(const QLocale &, int, QLocale::FormatType))
{
    const QString w = bare(word);
    if (w.size() < 3)
        return 0;
    for (const QLocale &l : {QLocale(QLocale::English), QLocale()})
        for (int i = 1; i <= count; ++i) {
            const QString full = bare(name(l, i, QLocale::LongFormat));
            if (w == full || (w.size() == 3 && full.startsWith(w)) || w == bare(name(l, i, QLocale::ShortFormat)))
                return i;
        }
    return 0;
}
int weekday(const QString &w)
{
    const int d = nameIndex(w, 7, [](const QLocale &l, int i, QLocale::FormatType f) { return l.standaloneDayName(i, f); });
    return d > 0 ? d : nameIndex(w, 7, [](const QLocale &l, int i, QLocale::FormatType f) { return l.dayName(i, f); });
}
int month(const QString &w)
{
    const int m = nameIndex(w, 12, [](const QLocale &l, int i, QLocale::FormatType f) { return l.monthName(i, f); });
    return m > 0 ? m : nameIndex(w, 12, [](const QLocale &l, int i, QLocale::FormatType f) { return l.standaloneMonthName(i, f); });
}

// the next one, never today
QDate nextWeekday(const QDate &today, int day)
{
    return today.addDays((day - today.dayOfWeek() + 6) % 7 + 1);
}

// without a year: this year, or next year once it's past
QDate dayInYear(int day, int month, const QString &year, const QDate &today)
{
    if (!year.isEmpty()) {
        const int y = year.toInt();
        return QDate(y < 100 ? 2000 + y : y, month, day);
    }
    const QDate d(today.year(), month, day);
    return d.isValid() && d >= today ? d : QDate(today.year() + 1, month, day);
}

} // namespace

Found find(const QString &text)
{
    static const QRegularExpression re(QStringLiteral(
        "(?<!\\S)@(\\d{4}-\\d{2}-\\d{2})(?![\\w-])"
        "|(?<!\\S)@\\{(\\d{4}-\\d{2}-\\d{2})\\}"
        "|\\x{1F4C5}\\x{FE0F}?\\s*(\\d{4}-\\d{2}-\\d{2})(?![\\w-])"
        "|\\[due::\\s*(\\d{4}-\\d{2}-\\d{2})\\s*\\]"));
    for (auto it = re.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        const int g = m.lastCapturedIndex();
        const QDate date = QDate::fromString(m.captured(g), Qt::ISODate);
        if (date.isValid())
            return {int(m.capturedStart()), int(m.capturedLength()), int(m.capturedStart(g)), date};
    }
    return {};
}

QString strip(const QString &text)
{
    const Found f = find(text);
    if (!f.valid())
        return text;
    int from = f.start;
    while (from > 0 && text.at(from - 1).isSpace())
        --from;
    int to = f.start + f.length;
    if (from == 0) // it came first: the space after it goes instead
        while (to < text.size() && text.at(to).isSpace())
            ++to;
    return text.left(from) + text.mid(to);
}

QString with(const QString &text, const QDate &date)
{
    if (!date.isValid())
        return strip(text);
    const QString iso = date.toString(Qt::ISODate);
    const Found f = find(text);
    if (f.valid())
        return text.left(f.dateAt) + iso + text.mid(f.dateAt + 10);
    int end = int(text.size());
    while (end > 0 && text.at(end - 1).isSpace())
        --end;
    return text.left(end) + QStringLiteral(" @") + iso;
}

QDate parse(const QString &words, const QDate &today)
{
    static const QRegularExpression isoRe(QStringLiteral("^\\d{4}-\\d{2}-\\d{2}$"));
    static const QRegularExpression countRe(
        QStringLiteral("^(?:in )?(\\d{1,3}|an?|one) ?(d|days?|w|weeks?|months?|years?)$"));
    static const QRegularExpression plusRe(QStringLiteral("^\\+(\\d{1,3})$"));
    static const QRegularExpression numbersRe(QStringLiteral("^(\\d{1,2})([./])(\\d{1,2})(?:\\2(\\d{4}|\\d{2})?)?$"));
    static const QRegularExpression dayMonthRe(QStringLiteral("^(\\d{1,2})(?:\\.|st|nd|rd|th)? (\\p{L}+)\\.?(?: (\\d{4}))?$"));
    static const QRegularExpression monthDayRe(QStringLiteral("^(\\p{L}+)\\.? (\\d{1,2})(?:st|nd|rd|th)?(?: (\\d{4}))?$"));

    const QString w = words.simplified().toLower();
    if (w.isEmpty())
        return {};
    if (isoRe.match(w).hasMatch())
        return QDate::fromString(w, Qt::ISODate);
    if (w == QLatin1String("today") || w == QLatin1String("tonight"))
        return today;
    if (w == QLatin1String("tomorrow") || w == QLatin1String("tmr") || w == QLatin1String("tmrw"))
        return today.addDays(1);
    if (w == QLatin1String("yesterday"))
        return today.addDays(-1);
    if (w == QLatin1String("weekend") || w == QLatin1String("this weekend"))
        return today.dayOfWeek() >= 6 ? today : nextWeekday(today, 6);
    if (w == QLatin1String("next week"))
        return nextWeekday(today, 1);
    if (w == QLatin1String("next month"))
        return QDate(today.year(), today.month(), 1).addMonths(1);
    if (const auto m = countRe.match(w); m.hasMatch()) {
        const int n = m.captured(1).at(0).isDigit() ? m.captured(1).toInt() : 1;
        switch (m.captured(2).at(0).toLatin1()) {
        case 'd': return today.addDays(n);
        case 'w': return today.addDays(7 * n);
        case 'm': return today.addMonths(n);
        default: return today.addYears(n);
        }
    }
    if (const auto m = plusRe.match(w); m.hasMatch())
        return today.addDays(m.captured(1).toInt());
    if (const auto m = numbersRe.match(w); m.hasMatch())
        return dayInYear(m.captured(1).toInt(), m.captured(3).toInt(), m.captured(4), today);
    if (const auto m = dayMonthRe.match(w); m.hasMatch())
        if (const int mo = month(m.captured(2)))
            return dayInYear(m.captured(1).toInt(), mo, m.captured(3), today);
    if (const auto m = monthDayRe.match(w); m.hasMatch())
        if (const int mo = month(m.captured(1)))
            return dayInYear(m.captured(2).toInt(), mo, m.captured(3), today);
    if (w.startsWith(QLatin1String("next "))) { // the one in next week
        const int d = weekday(w.mid(5));
        return d > 0 ? nextWeekday(today, 1).addDays(d - 1) : QDate();
    }
    const int d = weekday(w);
    return d > 0 ? nextWeekday(today, d) : QDate();
}

QString resolve(const QString &text, const QDate &today)
{
    static const QRegularExpression atRe(QStringLiteral("(?<!\\S)@(?=[^\\s@{])"));
    for (auto it = atRe.globalMatch(text); it.hasNext();) {
        const int at = int(it.next().capturedStart());
        // the longest run of words that is a date
        QVector<int> ends;
        for (int i = at + 1; i <= text.size() && ends.size() < 4; ++i)
            if (i == text.size() || text.at(i).isSpace())
                ends << i;
        for (int k = int(ends.size()) - 1; k >= 0; --k) {
            int end = ends[k];
            QDate d = parse(text.mid(at + 1, end - at - 1), today);
            if (!d.isValid() && end > at + 2 && QStringLiteral(",.;:!?)").contains(text.at(end - 1)))
                d = parse(text.mid(at + 1, --end - at - 1), today);
            if (d.isValid())
                return text.left(at) + QLatin1Char('@') + d.toString(Qt::ISODate) + text.mid(end);
        }
    }
    return text;
}

QVariantList suggest(const QString &query, const QDate &today)
{
    const QString q = query.simplified().toLower();
    QVariantList out;
    const auto add = [&](const QString &name, const QDate &d) {
        const QString iso = d.toString(Qt::ISODate);
        for (const QVariant &v : std::as_const(out))
            if (v.toMap().value(QStringLiteral("iso")).toString() == iso)
                return;
        out << QVariantMap{{"name", name}, {"folder", fullLabel(d)}, {"iso", iso}};
    };
    struct Named { QString name; QDate date; };
    QVector<Named> all{{tr("Today"), today}, {tr("Tomorrow"), today.addDays(1)}};
    for (int i = 2; i <= 7; ++i) {
        const QDate d = today.addDays(i);
        QString name = QLocale(QLocale::English).dayName(d.dayOfWeek());
        const QString local = QLocale().standaloneDayName(d.dayOfWeek());
        if (!q.isEmpty() && local.toLower().startsWith(q))
            name = local;
        all << Named{name, d};
    }
    all << Named{tr("Weekend"), parse(QStringLiteral("weekend"), today)}
        << Named{tr("Next week"), parse(QStringLiteral("next week"), today)}
        << Named{tr("Next month"), parse(QStringLiteral("next month"), today)};
    if (q.isEmpty()) {
        for (const int i : {0, 1})
            add(all[i].name, all[i].date);
        add(tr("Weekend"), parse(QStringLiteral("weekend"), today));
        add(tr("Next week"), parse(QStringLiteral("next week"), today));
        return out;
    }
    for (const Named &n : std::as_const(all))
        if (n.name.toLower().startsWith(q))
            add(n.name, n.date);
    const QDate d = parse(q, today);
    if (d.isValid())
        add(label(d, today), d);
    return out;
}

QString fullLabel(const QDate &date)
{
    return QLocale().toString(date, QStringLiteral("ddd d MMM yyyy"));
}

QString label(const QDate &date, const QDate &today)
{
    const qint64 days = today.daysTo(date);
    if (days == 0)
        return tr("Today");
    if (days == 1)
        return tr("Tomorrow");
    if (days == -1)
        return tr("Yesterday");
    // the year only when it could be mistaken
    return QLocale().toString(date, date.year() == today.year() || qAbs(days) < 60 ? QStringLiteral("ddd d MMM")
                                                                                    : QStringLiteral("d MMM yyyy"));
}

QString state(const QDate &date, const QDate &today, bool done)
{
    return done ? QStringLiteral("done") : date < today ? QStringLiteral("overdue")
         : date == today ? QStringLiteral("today") : QStringLiteral("later");
}

} // namespace DueDate
