#pragma once

#include <QFutureWatcher>
#include "catalog/catalogstore.h"

using CatalogWatcher = QFutureWatcher<CatalogRecord>;

// The GUI owns one reader, the last successful snapshot and one active job.
// Indexing workers own their connections and communicate through the future.
class ThumbnailManager : public QObject
{
    Q_OBJECT
public:
    ThumbnailManager(QObject *parent, const QString &path);
    ~ThumbnailManager() override;

    QMap<int, CatalogRecord> catalogs() const { return m_store.catalogs(); }
    QList<CatalogVolume> volumes();
    QList<TagRecord> tagsByCount() const { return m_store.tagsByCount(); }
    QList<TagRecord> tagsForVolume(int id) const { return m_store.tagsForVolume(id); }

    // Connect progress and completion before starting the job.
    CatalogWatcher *idleCatalogWatcher() { return m_watcher.isRunning() ? nullptr : &m_watcher; }
    CatalogWatcher *createCatalogAsync(QList<CatalogRecord> requests, VolumeOptions options);
    void cancelCreateCatalogAsync();
    bool deleteCatalog(int id);
    bool deleteAllCatalogs();
    bool updateCatalogName(int id, const QString &name);

signals:
    void catalogCreated(CatalogRecord catalog);

private:
    CatalogStore m_store;
    CatalogWatcher m_watcher;
    QList<CatalogVolume> m_snapshot;
    bool m_dirty = true;
};
