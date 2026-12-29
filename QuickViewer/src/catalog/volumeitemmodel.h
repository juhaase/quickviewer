#pragma once

#include <QAbstractListModel>
#include "models/catalog/catalogfilter.h"
#include "models/viewerprofile.h"

class VolumeItemModel : public QAbstractListModel
{
public:
    VolumeItemModel(QObject *parent, const ViewerProfile::Catalog &settings);
    QVariant data(const QModelIndex &index, int role) const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    const CatalogVolume *volume(const QModelIndex &index) const;
    qsizetype total() const { return m_volumes.size(); }
    QSize cellSize() const;
    void setVolumes(QList<CatalogVolume> volumes, CatalogFilter filter);
    void setFilter(CatalogFilter filter);
    void refreshAppearance();

private:
    const ViewerProfile::Catalog &m_settings;
    QList<CatalogVolume> m_volumes;
    CatalogFilter m_filter;
    QList<qsizetype> m_rows;
};
