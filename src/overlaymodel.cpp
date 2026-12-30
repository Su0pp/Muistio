#include "overlaymodel.h"

#include <QHash>

static const int kItemRole = Qt::UserRole + 1;

static QString idOf(const QVariant &item)
{
    return item.toMap().value(QStringLiteral("id")).toString();
}

QVariant OverlayModel::data(const QModelIndex &index, int role) const
{
    if (role != kItemRole || index.row() < 0 || index.row() >= m_items.size())
        return {};
    return m_items.at(index.row());
}

QHash<int, QByteArray> OverlayModel::roleNames() const
{
    return {{kItemRole, "overlay"}};
}

void OverlayModel::setItems(const QVariantList &items)
{
    QHash<QString, int> wanted;
    for (int i = 0; i < items.size(); ++i)
        wanted.insert(idOf(items[i]), i);
    // rows that are gone, or that would be out of order
    int last = int(items.size());
    for (int row = int(m_items.size()) - 1; row >= 0;) {
        int first = row;
        const auto stays = [&](int r) {
            const int at = wanted.value(idOf(m_items[r]), -1);
            return at >= 0 && at < last ? at : -1;
        };
        if (const int at = stays(row); at >= 0) {
            last = at;
            --row;
            continue;
        }
        while (first > 0 && stays(first - 1) < 0)
            --first;
        beginRemoveRows({}, first, row);
        m_items.erase(m_items.begin() + first, m_items.begin() + row + 1);
        endRemoveRows();
        row = first - 1;
    }
    for (int i = 0; i < items.size(); ++i) {
        if (i < m_items.size() && idOf(m_items[i]) == idOf(items[i])) {
            if (m_items[i] != items[i]) {
                m_items[i] = items[i];
                emit dataChanged(index(i), index(i), {kItemRole});
            }
            continue;
        }
        const QString next = i < m_items.size() ? idOf(m_items[i]) : QString();
        int end = i + 1;
        while (end < items.size() && (next.isNull() || idOf(items[end]) != next))
            ++end;
        beginInsertRows({}, i, end - 1);
        for (int j = i; j < end; ++j)
            m_items.insert(j, items[j]);
        endInsertRows();
        i = end - 1;
    }
}
