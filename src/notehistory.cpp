#include "notehistory.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace {

const QString kStamp = QStringLiteral("yyyyMMdd-HHmmss-zzz");

QString readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll());
}

// versions in a note's history folder, newest first
QFileInfoList listVersions(const QString &dir)
{
    QDir d(dir);
    QFileInfoList files = d.entryInfoList({QStringLiteral("*.md")}, QDir::Files, QDir::Name | QDir::Reversed);
    return files;
}

QDateTime timeOf(const QFileInfo &fi)
{
    return QDateTime::fromString(fi.completeBaseName().left(kStamp.size()), kStamp);
}

int wordCount(const QString &text)
{
    static const QRegularExpression wordRe(QStringLiteral("[\\p{L}\\p{N}]+"));
    int n = 0;
    for (auto it = wordRe.globalMatch(text); it.hasNext(); it.next())
        ++n;
    return n;
}

} // namespace

NoteHistory::NoteHistory(QSettings *settings, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
{
}

void NoteHistory::setRoot(const QString &root)
{
    m_root = QDir::cleanPath(root);
    const QByteArray id = QCryptographicHash::hash(m_root.toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
    m_base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Muistio/history/")
             + QFileInfo(m_root).fileName() + QLatin1Char('-') + QString::fromLatin1(id);
}

bool NoteHistory::enabled() const
{
    return m_settings->value(QStringLiteral("historyEnabled"), true).toBool();
}

QString NoteHistory::dirFor(const QString &path) const
{
    const QString p = QDir::cleanPath(path);
    if (p.startsWith(m_root + QLatin1Char('/')))
        return m_base + QLatin1Char('/') + p.mid(m_root.size() + 1);
    // a file opened from outside the notes folder
    const QByteArray id = QCryptographicHash::hash(p.toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
    return m_base + QStringLiteral("/.outside/") + QFileInfo(p).fileName() + QLatin1Char('-') + QString::fromLatin1(id);
}

bool NoteHistory::snapshot(const QString &path, const QString &text, const QString &reason, bool force)
{
    if (!enabled() || m_base.isEmpty() || text.trimmed().isEmpty())
        return false;
    const QString dir = dirFor(path);
    const QFileInfoList existing = listVersions(dir);
    if (!existing.isEmpty()) {
        const QFileInfo &newest = existing.first();
        if (readAll(newest.absoluteFilePath()) == text)
            return false;
        const int minutes = m_settings->value(QStringLiteral("historyInterval"), 5).toInt();
        if (!force && timeOf(newest).secsTo(QDateTime::currentDateTime()) < minutes * 60)
            return false;
    }
    if (!QDir().mkpath(dir))
        return false;
    QSaveFile f(dir + QLatin1Char('/') + QDateTime::currentDateTime().toString(kStamp) + QLatin1Char('-')
                + reason + QStringLiteral(".md"));
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(text.toUtf8());
    if (!f.commit())
        return false;
    prune(dir);
    return true;
}

void NoteHistory::prune(const QString &dir) const
{
    const int days = m_settings->value(QStringLiteral("historyDays"), 30).toInt();
    const int maxVersions = 200;
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-days);
    const QFileInfoList files = listVersions(dir);
    for (int i = 0; i < files.size(); ++i) {
        // always keep the newest few, whatever their age
        if (i < 5)
            continue;
        if (i >= maxVersions || (days > 0 && timeOf(files[i]) < cutoff))
            QFile::remove(files[i].absoluteFilePath());
    }
}

void NoteHistory::moved(const QString &from, const QString &to)
{
    if (m_base.isEmpty())
        return;
    const QString a = dirFor(from), b = dirFor(to);
    if (!QFileInfo(a).isDir() || QFileInfo::exists(b))
        return;
    QDir().mkpath(QFileInfo(b).absolutePath());
    QDir().rename(a, b);
}

QVariantList NoteHistory::versions(const QString &path) const
{
    QVariantList out;
    for (const QFileInfo &fi : listVersions(dirFor(path))) {
        const QString text = readAll(fi.absoluteFilePath());
        const QString base = fi.completeBaseName();
        out << QVariantMap{{"id", fi.absoluteFilePath()},
                           {"time", timeOf(fi).toMSecsSinceEpoch()},
                           {"reason", base.mid(kStamp.size() + 1)},
                           {"words", wordCount(text)},
                           {"chars", text.size()}};
    }
    return out;
}

QString NoteHistory::versionText(const QString &id) const
{
    if (!QDir::cleanPath(id).startsWith(m_base + QLatin1Char('/')))
        return {};
    return readAll(id);
}

bool NoteHistory::deleteVersion(const QString &id)
{
    if (!QDir::cleanPath(id).startsWith(m_base + QLatin1Char('/')))
        return false;
    return QFile::remove(id);
}

qint64 NoteHistory::oldest(const QString &path) const
{
    const QFileInfoList all = m_base.isEmpty() ? QFileInfoList() : listVersions(dirFor(path));
    return all.isEmpty() ? 0 : timeOf(all.last()).toMSecsSinceEpoch();
}

int NoteHistory::clear(const QString &path)
{
    int n = 0;
    for (const QFileInfo &fi : listVersions(dirFor(path)))
        if (QFile::remove(fi.absoluteFilePath()))
            ++n;
    QDir().rmdir(dirFor(path));
    return n;
}

// Myers' diff on lines; notes are small enough for the simple O((N+M)D) version.
static QVector<QPair<char, int>> diffOps(const QStringList &a, const QStringList &b)
{
    const int n = int(a.size()), m = int(b.size());
    const int max = n + m;
    if (max <= 0)
        return {};
    QVector<int> v(qsizetype(max) * 2 + 2, 0);
    // trace[d] holds v for k in [-d, d] as it was before step d (index k + d)
    QVector<QVector<int>> trace;
    int dFound = -1;
    for (int d = 0; d <= max; ++d) {
        trace << v.mid(max - d, 2 * d + 1);
        for (int k = -d; k <= d; k += 2) {
            int x;
            if (k == -d || (k != d && v[max + k - 1] < v[max + k + 1]))
                x = v[max + k + 1];
            else
                x = v[max + k - 1] + 1;
            int y = x - k;
            while (x < n && y < m && a[x] == b[y]) {
                ++x;
                ++y;
            }
            v[max + k] = x;
            if (x >= n && y >= m) {
                dFound = d;
                break;
            }
        }
        if (dFound >= 0)
            break;
        if (d >= 2000) // wildly different texts: show it all as replaced
            break;
    }
    QVector<QPair<char, int>> ops; // ('=', aIndex) ('-', aIndex) ('+', bIndex), built backwards
    if (dFound < 0) {
        for (int i = m - 1; i >= 0; --i)
            ops << qMakePair('+', i);
        for (int i = n - 1; i >= 0; --i)
            ops << qMakePair('-', i);
        std::reverse(ops.begin(), ops.end());
        return ops;
    }
    int x = n, y = m;
    for (int d = dFound; d > 0; --d) {
        const QVector<int> &pv = trace[d];
        auto at = [&pv, d](int k) { return pv[k + d]; };
        const int k = x - y;
        int prevK;
        if (k == -d || (k != d && at(k - 1) < at(k + 1)))
            prevK = k + 1;
        else
            prevK = k - 1;
        const int prevX = at(prevK);
        const int prevY = prevX - prevK;
        while (x > prevX && y > prevY) {
            ops << qMakePair('=', --x);
            --y;
        }
        if (x == prevX)
            ops << qMakePair('+', --y);
        else
            ops << qMakePair('-', --x);
    }
    while (x > 0 && y > 0) {
        ops << qMakePair('=', --x);
        --y;
    }
    std::reverse(ops.begin(), ops.end());
    return ops;
}

QVariantList NoteHistory::diff(const QString &a, const QString &b, int context) const
{
    const QStringList la = a.split(QLatin1Char('\n')), lb = b.split(QLatin1Char('\n'));
    const auto ops = diffOps(la, lb);

    struct Row { char kind; QString text; int oldLine; int newLine; };
    QVector<Row> rows;
    int ia = 0, ib = 0;
    for (const auto &op : ops) {
        if (op.first == '=') {
            rows << Row{'=', la[op.second], ia + 1, ib + 1};
            ++ia;
            ++ib;
        } else if (op.first == '-') {
            rows << Row{'-', la[op.second], ia + 1, 0};
            ++ia;
        } else {
            rows << Row{'+', lb[op.second], 0, ib + 1};
            ++ib;
        }
    }
    // keep `context` unchanged lines around each change, fold the rest
    QVector<bool> keep(rows.size(), false);
    for (int i = 0; i < rows.size(); ++i)
        if (rows[i].kind != '=')
            for (int j = qMax(0, i - context); j <= qMin(int(rows.size()) - 1, i + context); ++j)
                keep[j] = true;
    QVariantList out;
    for (int i = 0; i < rows.size();) {
        if (!keep[i]) {
            int j = i;
            while (j < rows.size() && !keep[j])
                ++j;
            out << QVariantMap{{"kind", "skip"}, {"count", j - i}, {"oldLine", rows[i].oldLine}};
            i = j;
            continue;
        }
        const Row &r = rows[i];
        out << QVariantMap{{"kind", r.kind == '=' ? "same" : r.kind == '-' ? "del" : "add"},
                           {"text", r.text}, {"oldLine", r.oldLine}, {"newLine", r.newLine}};
        ++i;
    }
    return out;
}

QVariantMap NoteHistory::diffStats(const QString &a, const QString &b) const
{
    const auto ops = diffOps(a.split(QLatin1Char('\n')), b.split(QLatin1Char('\n')));
    int added = 0, removed = 0;
    for (const auto &op : ops) {
        if (op.first == '+')
            ++added;
        else if (op.first == '-')
            ++removed;
    }
    return {{"added", added}, {"removed", removed}};
}
