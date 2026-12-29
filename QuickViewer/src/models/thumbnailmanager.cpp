#include "thumbnailmanager.h"

#include <QtConcurrent/QtConcurrentRun>
#include "volumemanager.h"

ThumbnailManager::ThumbnailManager(QObject *parent, const QString &path)
    : QObject(parent), m_store(path)
{
    connect(&m_watcher, &CatalogWatcher::resultReadyAt, this, [this](int index) {
        const auto catalog = m_watcher.resultAt(index);
        if (catalog.created) {
            m_dirty = true;
            emit catalogCreated(catalog);
        }
    });
}

ThumbnailManager::~ThumbnailManager()
{
    cancelCreateCatalogAsync();
    m_watcher.waitForFinished();
}

CatalogWatcher *ThumbnailManager::createCatalogAsync(QList<CatalogRecord> requests, VolumeOptions options)
{
    if (!idleCatalogWatcher())
        return nullptr;
    m_dirty = true;
    m_watcher.setFuture(QtConcurrent::run(
        [path = m_store.path(), requests = std::move(requests), options = std::move(options)]
        (QPromise<CatalogRecord> &progress) {
            CatalogStore writer(path);
            for (const auto &request : requests) {
                if (progress.isCanceled())
                    break;
                progress.addResult(writer.createCatalog(request, progress, options));
            }
        }));
    return &m_watcher;
}

void ThumbnailManager::cancelCreateCatalogAsync()
{
    if (m_watcher.isRunning())
        m_watcher.cancel();
}

QList<CatalogVolume> ThumbnailManager::volumes()
{
    if (m_dirty) {
        // A read begun during indexing may predate the final commit. Keep
        // it dirty even if the worker finishes while the query is running.
        const bool indexing = m_watcher.isRunning();
        if (auto fresh = m_store.volumes()) {
            m_snapshot = std::move(*fresh);
            m_dirty = indexing;
        }
    }
    return m_snapshot;
}

bool ThumbnailManager::deleteCatalog(int id)
{
    if (m_watcher.isRunning() || !m_store.deleteCatalog(id))
        return false;
    m_dirty = true;
    return true;
}

bool ThumbnailManager::deleteAllCatalogs()
{
    if (m_watcher.isRunning() || !m_store.deleteAllCatalogs())
        return false;
    m_snapshot.clear();
    m_dirty = false;
    return true;
}

bool ThumbnailManager::updateCatalogName(int id, const QString &name)
{
    return !m_watcher.isRunning() && m_store.updateCatalogName(id, name);
}
