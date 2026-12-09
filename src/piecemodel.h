#pragma once

#include <QAbstractListModel>
#include <QStringList>

class Backend;

// The pieces the canvas shows: those of devices OpenRGB has right now. A
// change to a piece updates its row in place, so a piece being dragged keeps
// its delegate.
class PieceModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        LabelRole,
        DeviceNameRole,
        ShapeRole,
        XRole,
        YRole,
        WRole,
        HRole,
        RotationRole,
        PlacedRole,
        SelectedRole,
        ControlledRole,
    };

    explicit PieceModel(Backend *backend);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Reads the pieces again: a reset when the set changed, else row updates.
    void refresh();

private:
    Backend *m_backend;
    QStringList m_ids;
};
