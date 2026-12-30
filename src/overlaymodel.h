#pragma once

#include <QAbstractListModel>
#include <QVariantList>

// What the editor draws over the text on screen: checkboxes, bullets, spelling
// marks. When the list changes, items with the same "id" stay the same row, so
// the view moves what it has instead of making it all again.
class OverlayModel : public QAbstractListModel
{
    Q_OBJECT
public:
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_items.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    Q_INVOKABLE void setItems(const QVariantList &items);

private:
    QVariantList m_items;
};
