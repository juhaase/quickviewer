#pragma once

#include <QMap>
#include <QPromise>
#include <QSqlDatabase>
#include <optional>
#include "catalogrecords.h"
#include "catalogtitle.h"

struct VolumeOptions;

// Create, use and destroy each connection on one thread. Never pass a
// database handle across a job boundary.
class CatalogStore
{
public:
    explicit CatalogStore(const QString &path);
    ~CatalogStore();
    Q_DISABLE_COPY_MOVE(CatalogStore)

    QString path() const { return m_db.databaseName(); }
    QMap<int, CatalogRecord> catalogs() const;
    std::optional<QList<CatalogVolume>> volumes() const;
    QList<TagRecord> tagsByCount() const;
    QList<TagRecord> tagsForVolume(int id) const;

    bool deleteCatalog(int id);
    bool deleteAllCatalogs();
    bool updateCatalogName(int id, const QString &name);
    CatalogRecord createCatalog(const CatalogRecord &request, QPromise<CatalogRecord> &progress,
                                const VolumeOptions &options);

private:
    QSqlDatabase m_db;
};
