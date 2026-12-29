#include "volumeitemmodel.h"

#include <QIcon>
#include <QImage>
#include <QPixmap>

VolumeItemModel::VolumeItemModel(QObject *parent, const ViewerProfile::Catalog &settings)
    : QAbstractListModel(parent), m_settings(settings)
{
}

QSize VolumeItemModel::cellSize() const
{
    switch (m_settings.viewMode) {
    case qvEnums::List: return {m_settings.iconLongText ? 300 : 200, 100};
    case qvEnums::Icon: return {150, m_settings.iconLongText ? 170 : 120};
    default: return {100, 100};
    }
}

QVariant VolumeItemModel::data(const QModelIndex &index, int role) const
{
    const auto *item = volume(index);
    if (!item)
        return {};
    switch (role) {
    case Qt::DisplayRole:
        if (m_settings.viewMode == qvEnums::IconNoText)
            return {};
        return m_settings.titleWithoutOptions ? item->title : item->fileName;
    case Qt::DecorationRole:
        return QIcon(QPixmap::fromImage(QImage::fromData(item->thumbnail)));
    case Qt::SizeHintRole:
        return cellSize();
    default:
        return {};
    }
}

int VolumeItemModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

const CatalogVolume *VolumeItemModel::volume(const QModelIndex &index) const
{
    if (index.model() != this || index.column() != 0 || index.row() < 0 || index.row() >= m_rows.size())
        return nullptr;
    return &m_volumes.at(m_rows.at(index.row()));
}

void VolumeItemModel::setVolumes(QList<CatalogVolume> volumes, CatalogFilter filter)
{
    auto rows = filter.select(volumes);
    beginResetModel();
    m_volumes = std::move(volumes);
    m_filter = std::move(filter);
    m_rows = std::move(rows);
    endResetModel();
}

void VolumeItemModel::setFilter(CatalogFilter filter)
{
    if (filter != m_filter)
        setVolumes(m_volumes, std::move(filter));
}

void VolumeItemModel::refreshAppearance()
{
    if (!m_rows.isEmpty())
        emit dataChanged(index(0, 0), index(rowCount() - 1, 0), {Qt::DisplayRole, Qt::SizeHintRole});
}
