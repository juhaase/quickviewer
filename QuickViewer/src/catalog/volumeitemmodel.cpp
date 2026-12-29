#include "volumeitemmodel.h"
#include "qvapplication.h"

VolumeItemModel::VolumeItemModel(QObject* parent)
    : QAbstractListModel(parent)
    , m_catalogViewMode(qvEnums::Icon)
{

}

QVariant VolumeItemModel::data(const QModelIndex &index, int role) const
{
    const auto *vtr = volume(index);
    if (!vtr)
        return {};
    switch(role) {
    case Qt::DisplayRole:
        if(m_catalogViewMode == qvEnums::IconNoText)
           return QVariant();
        return qApp->profile().catalog.titleWithoutOptions ? vtr->name :  vtr->realname;
    case Qt::DecorationRole:
        return QIcon(QPixmap::fromImage(QImage::fromData(vtr->thumbnail)));
    case Qt::SizeHintRole:
        if(qApp->profile().catalog.iconLongText)
            return m_catalogViewMode == qvEnums::List ? QSize(300, 100) :
                   m_catalogViewMode == qvEnums::Icon ? QSize(150, 170) : QSize(100, 100);
        else
            return m_catalogViewMode == qvEnums::List ? QSize(200, 100) :
                   m_catalogViewMode == qvEnums::Icon ? QSize(150, 120) : QSize(100, 100);
    }
    return QVariant();
}

int VolumeItemModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_volumes.size();
}

const VolumeThumbRecord *VolumeItemModel::volume(const QModelIndex &index) const
{
    if (index.model() != this || index.column() != 0 || index.row() < 0 || index.row() >= m_volumes.size())
        return nullptr;
    return &m_volumes.at(index.row());
}

void VolumeItemModel::setVolumes(QList<VolumeThumbRecord> volumes)
{
    beginResetModel();
    m_volumes = std::move(volumes);
    endResetModel();
}

void VolumeItemModel::setViewMode(qvEnums::CatalogViewMode viewMode)
{
    m_catalogViewMode = viewMode;
    if (!m_volumes.isEmpty())
        emit dataChanged(index(0, 0), index(rowCount() - 1, 0));
}
