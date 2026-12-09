#include "piecemodel.h"

#include "backend.h"

PieceModel::PieceModel(Backend *backend) : QAbstractListModel(backend), m_backend(backend) {}

int PieceModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_ids.size()); }

QHash<int, QByteArray> PieceModel::roleNames() const {
    return {{IdRole, "pieceId"},     {LabelRole, "label"},       {DeviceNameRole, "deviceName"},
            {ShapeRole, "shape"},     {XRole, "cx"},              {YRole, "cy"},
            {WRole, "w"},             {HRole, "h"},               {RotationRole, "angle"},
            {PlacedRole, "placed"},   {SelectedRole, "selected"}, {ControlledRole, "controlled"}};
}

QVariant PieceModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_ids.size())
        return {};
    const Piece *piece = m_backend->piece(m_ids[index.row()]);
    if (!piece)
        return {};
    switch (role) {
    case IdRole: return piece->id;
    case LabelRole: return m_backend->pieceLabel(*piece);
    case DeviceNameRole: return m_backend->deviceName(piece->device);
    case ShapeRole: return Layout::shapeName(piece->shape);
    case XRole: return piece->x;
    case YRole: return piece->y;
    case WRole: return piece->w;
    case HRole: return piece->h;
    case RotationRole: return piece->rotation;
    case PlacedRole: return piece->placed;
    case SelectedRole: return piece->id == m_backend->selected();
    case ControlledRole: return m_backend->deviceControlled(piece->device);
    default: return {};
    }
}

void PieceModel::refresh() {
    QStringList ids;
    for (const Piece &piece : m_backend->document().pieces) {
        if (!m_backend->deviceName(piece.device).isEmpty())
            ids << piece.id;
    }
    if (ids != m_ids) {
        beginResetModel();
        m_ids = ids;
        endResetModel();
    } else if (!m_ids.isEmpty()) {
        emit dataChanged(index(0), index(int(m_ids.size()) - 1));
    }
}
