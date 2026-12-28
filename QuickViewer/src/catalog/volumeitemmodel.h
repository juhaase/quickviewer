#ifndef VOLUMEITEMMODEL_H
#define VOLUMEITEMMODEL_H

#include <QtWidgets>
#include "models/thumbnailmanager.h"
#include "qv_init.h"

class VolumeItemModel : public QAbstractListModel
{
public:
    VolumeItemModel(QObject* parent);
    QVariant data(const QModelIndex &index, int role) const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    const VolumeThumbRecord *volume(const QModelIndex &index) const;
    void setVolumes(QList<VolumeThumbRecord> volumes);
    void setViewMode(qvEnums::CatalogViewMode viewMode);

private:
    QList<VolumeThumbRecord> m_volumes;
    qvEnums::CatalogViewMode m_catalogViewMode;
};

#endif // VOLUMEITEMMODEL_H
