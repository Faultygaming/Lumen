#pragma once

#include <QAbstractListModel>
#include <QVariantList>

// The Devices list: one row per device, holding the map Backend::devices()
// gives for it. While the same devices are there, a change updates only the
// rows that changed, so the list keeps its place and its cards; it resets
// only when devices come or go.
class DeviceModel : public QAbstractListModel {
    Q_OBJECT

public:
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void refresh(const QVariantList &devices);

private:
    QVariantList m_rows;
};
