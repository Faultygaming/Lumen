#include "devicemodel.h"

namespace {

// The one role, named so a delegate's `required property var modelData` takes it.
constexpr int DeviceRole = Qt::UserRole + 1;

QStringList keys(const QVariantList &devices) {
    QStringList keys;
    for (const QVariant &device : devices)
        keys << device.toMap().value("key").toString();
    return keys;
}

} // namespace

int DeviceModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_rows.size()); }

QVariant DeviceModel::data(const QModelIndex &index, int role) const {
    if (role != DeviceRole || !index.isValid() || index.row() >= m_rows.size())
        return {};
    return m_rows.at(index.row());
}

QHash<int, QByteArray> DeviceModel::roleNames() const { return {{DeviceRole, "modelData"}}; }

void DeviceModel::refresh(const QVariantList &devices) {
    if (keys(devices) != keys(m_rows)) {
        beginResetModel();
        m_rows = devices;
        endResetModel();
        return;
    }
    for (int row = 0; row < devices.size(); ++row) {
        if (devices.at(row) == m_rows.at(row))
            continue;
        m_rows[row] = devices.at(row);
        emit dataChanged(index(row), index(row), {DeviceRole});
    }
}
