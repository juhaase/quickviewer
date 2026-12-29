#ifndef VOLUMEITEMMODEL_H
#define VOLUMEITEMMODEL_H

#include <QtWidgets>
#include "models/catalog/catalogrecords.h"
#include "qv_init.h"

class VolumeItemModel : public QAbstractListModel
{
public:
    VolumeItemModel(QObject* parent);
    QVariant data(const QModelIndex &index, int role) const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    const CatalogVolume *volume(const QModelIndex &index) const;
    void setVolumes(QList<CatalogVolume> volumes);
    void setViewMode(qvEnums::CatalogViewMode viewMode);

private:
    QList<CatalogVolume> m_volumes;
    qvEnums::CatalogViewMode m_catalogViewMode;
};

#endif // VOLUMEITEMMODEL_H
