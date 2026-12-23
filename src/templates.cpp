#include "templates.h"

#include <QLocale>
#include <QRegularExpression>

namespace Templates {

QString qtFormat(const QString &format)
{
    QString out;
    bool qtQuoted = false, bracketed = false;
    for (const QChar c : format) {
        if (bracketed) {
            if (c == QLatin1Char(']')) {
                bracketed = false;
                out += QLatin1Char('\'');
            } else {
                out += c == QLatin1Char('\'') ? QStringLiteral("''") : QString(c);
            }
        } else if (c == QLatin1Char('\'')) {
            qtQuoted = !qtQuoted;
            out += c;
        } else if (qtQuoted) {
            out += c;
        } else if (c == QLatin1Char('[')) {
            bracketed = true;
            out += QLatin1Char('\'');
        } else if (c == QLatin1Char('Y')) {
            out += QLatin1Char('y');
        } else if (c == QLatin1Char('D')) {
            out += QLatin1Char('d');
        } else {
            out += c;
        }
    }
    if (bracketed || qtQuoted)
        out += QLatin1Char('\'');
    return out;
}

Filled fill(const QString &text, const QString &title, const QDateTime &when)
{
    static const QRegularExpression re(
        QStringLiteral("\\{\\{\\s*(date|time|title|yesterday|tomorrow|cursor)\\s*(?::([^{}\\n]*))?\\}\\}"),
        QRegularExpression::CaseInsensitiveOption);
    Filled out;
    int last = 0;
    for (auto it = re.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        out.text += QStringView(text).mid(last, m.capturedStart() - last);
        last = int(m.capturedEnd());

        const QString name = m.captured(1).toLower();
        if (name == QLatin1String("title")) {
            out.text += title;
            continue;
        }
        if (name == QLatin1String("cursor")) {
            if (out.cursor < 0)
                out.cursor = int(out.text.size());
            continue;
        }
        QString format = qtFormat(m.captured(2).trimmed());
        if (format.isEmpty())
            format = name == QLatin1String("time") ? QStringLiteral("HH:mm") : QStringLiteral("yyyy-MM-dd");
        const int days = name == QLatin1String("yesterday") ? -1 : name == QLatin1String("tomorrow") ? 1 : 0;
        out.text += QLocale().toString(when.addDays(days), format);
    }
    out.text += QStringView(text).mid(last);
    if (out.cursor < 0)
        out.cursor = int(out.text.size());
    return out;
}

} // namespace Templates
