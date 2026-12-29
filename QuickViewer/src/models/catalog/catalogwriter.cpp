#include "catalogstore.h"
#include "viewertrace.h"
#include "volumescan.h"
#include "volumemanager.h"

#include <QQueue>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>
#include <vector>
#ifdef Q_OS_WIN
#include <Shlwapi.h>
#endif

namespace {
bool execute(QSqlQuery &query, std::initializer_list<QVariant> values)
{
    int index = 0;
    for (const auto &value : values)
        query.bindValue(index++, value);
    if (query.exec())
        return true;
    qWarning() << "Catalog write failed:" << query.lastError();
    return false;
}

// Prepared statements and tag IDs live for exactly one catalog transaction.
// Rolling it back also discards every ID allocated during the failed attempt.
class CatalogWriter
{
public:
    CatalogWriter(QSqlDatabase &db, int catalogId) : m_db(db), m_catalogId(catalogId) {}

    bool prepare()
    {
        QSqlQuery tags(m_db);
        if (!tags.exec("SELECT id, type_id, name FROM t_tags"))
            return false;
        while (tags.next()) {
            const auto key = std::pair{tags.value(1).toInt(), tags.value(2).toString().toLower()};
            m_tags.insert(key, tags.value(0).toInt());
        }
        return !tags.lastError().isValid()
            && m_volume.prepare("INSERT INTO t_volumes (name,realname,path,catalog_id,parent_id) VALUES (?,?,?,?,?)")
            && m_tag.prepare("INSERT INTO t_tags (name,type_id) VALUES (?,?)")
            && m_entry.prepare("INSERT INTO t_volumetags (volume_id,tag_id,catalog_id) VALUES (?,?,?)")
            && m_thumbnail.prepare("INSERT INTO t_thumbnails (width,height,thumbnail,created_at) VALUES (?,?,?,?)")
            && m_file.prepare("INSERT INTO t_files (volume_id,name,size,width,height,thumb_id,created_at,updated_at) "
                              "VALUES (?,?,?,?,?,?,?,?)")
            && m_fileOrder.prepare("INSERT INTO t_fileorders (id,volume_id,filename_asc) VALUES (?,?,0)")
            && m_front.prepare("UPDATE t_volumes SET frontpage_id=?, thumb_id=? WHERE id=?");
    }

    int insert(const VolumeScan &scan, int parent)
    {
        QV_TRACE(InsertVolume);
        const auto fileName = QFileInfo(scan.path).fileName();
        const auto title = CatalogTitle::parse(fileName);
        if (!execute(m_volume, {title.name, fileName, QDir::toNativeSeparators(scan.path), m_catalogId, parent}))
            return -1;
        const int id = m_volume.lastInsertId().toInt();
        for (const auto &tag : title.tags) {
            const auto key = std::pair{static_cast<int>(tag.kind), tag.name.toLower()};
            auto it = m_tags.find(key);
            if (it == m_tags.end()) {
                if (!execute(m_tag, {tag.name, key.first}))
                    return -1;
                it = m_tags.insert(key, m_tag.lastInsertId().toInt());
            }
            if (!execute(m_entry, {id, it.value(), m_catalogId}))
                return -1;
        }
        if (!scan.cover.jpeg.isEmpty() && !setCover(id, scan.cover))
            return -1;
        return id;
    }

private:
    bool setCover(int volumeId, const CatalogCover &cover)
    {
        if (!execute(m_thumbnail, {cover.thumbnailSize.width(), cover.thumbnailSize.height(),
                                   cover.jpeg, cover.created}))
            return false;
        const auto thumbnailId = m_thumbnail.lastInsertId();
        if (!execute(m_file, {volumeId, cover.filename, cover.info.size(), cover.imageSize.width(),
                              cover.imageSize.height(), thumbnailId, cover.created, cover.info.lastModified()}))
            return false;
        const auto fileId = m_file.lastInsertId();
        return execute(m_fileOrder, {fileId, volumeId}) && execute(m_front, {fileId, thumbnailId, volumeId});
    }

    QSqlDatabase &m_db;
    const int m_catalogId;
    QHash<std::pair<int, QString>, int> m_tags;
    QSqlQuery m_volume{m_db}, m_tag{m_db}, m_entry{m_db};
    QSqlQuery m_thumbnail{m_db}, m_file{m_db}, m_fileOrder{m_db}, m_front{m_db};
};

bool updateVolumeOrders(QSqlDatabase &db, const QPromise<CatalogRecord> &progress)
{
    QV_TRACE(CatalogOrder);
    struct Order {
        int id;
        int parent;
        std::wstring title;
    };
    QSqlQuery query(db);
    if (!query.exec("DELETE FROM t_volumeorders") || !query.exec("SELECT id, parent_id, realname FROM t_volumes"))
        return false;
    std::vector<Order> volumes;
    while (query.next()) {
        if (progress.isCanceled())
            return false;
        volumes.emplace_back(query.value(0).toInt(), query.value(1).toInt(),
                             query.value(2).toString().toLower().toStdWString());
    }
    if (query.lastError().isValid())
        return false;
    const auto less = [](const std::wstring &left, const std::wstring &right) {
#ifdef Q_OS_WIN
        return ::StrCmpLogicalW(left.c_str(), right.c_str()) < 0;
#else
        return left < right;
#endif
    };
    std::ranges::sort(volumes, less, &Order::title);
    if (!query.prepare("INSERT INTO t_volumeorders (id,parent_id,volumename_asc) VALUES (?,?,?)"))
        return false;
    int position = 0;
    for (const auto &item : volumes)
        if (progress.isCanceled() || !execute(query, {item.id, item.parent, position++}))
            return false;
    return true;
}

// Scan concurrently but consume results in discovery order. Only paths and
// parent IDs wait in the queue. Bound the number of decoded covers in flight.
int indexTree(const QString &root, CatalogWriter &writer, QPromise<CatalogRecord> &progress,
              const VolumeOptions &options)
{
    struct Pending {
        QString path;
        int parent;
    };
    struct Active {
        QFuture<VolumeScan> scan;
        int parent;
    };
    QQueue<Pending> pending;
    QQueue<Active> active;
    const auto drain = qScopeGuard([&] {
        for (auto &job : active)
            job.scan.cancel();
        for (auto &job : active)
            job.scan.waitForFinished();
    });

    const int workers = qMax(0, QThreadPool::globalInstance()->maxThreadCount() - 1);
    QSet<QString> visited{QFileInfo(root).canonicalFilePath()};
    int completed = progress.future().progressValue();
    int scheduled = completed;
    int base = -1;
    pending.enqueue({root, -1});
    progress.setProgressRange(0, ++scheduled);
    while (!pending.isEmpty() || !active.isEmpty()) {
        while (!pending.isEmpty() && active.size() < workers) {
            if (progress.isCanceled())
                return -1;
            const auto next = pending.dequeue();
            active.enqueue({QtConcurrent::run(VolumeScan::read, next.path, options), next.parent});
        }
        // If the next insert would block, let the writer scan one more
        // cover. Queue it behind earlier jobs to preserve discovery order.
        // On a single-thread pool all scans take this path.
        if (!pending.isEmpty() && (active.isEmpty() || !active.head().scan.isFinished())) {
            if (progress.isCanceled())
                return -1;
            const auto next = pending.dequeue();
            auto scan = VolumeScan::read(next.path, options);
            active.enqueue({QtFuture::makeReadyValueFuture(std::move(scan)), next.parent});
        }
        auto current = active.dequeue();
        const auto scan = current.scan.takeResult();
        if (progress.isCanceled())
            return -1;
        const int id = writer.insert(scan, current.parent);
        if (id <= 0)
            return -1;
        if (current.parent == -1)
            base = id;

        const QDir folder(scan.path);
        for (const auto &name : scan.children) {
            if (progress.isCanceled())
                return -1;
            const QFileInfo entry(folder.filePath(name));
            if (entry.isDir() && (entry.isSymLink() || entry.isJunction()))
                continue;
            const auto canonical = entry.canonicalFilePath();
            if (canonical.isEmpty() || visited.contains(canonical))
                continue;
            visited.insert(canonical);
            pending.enqueue({entry.filePath(), id});
            ++scheduled;
        }
        progress.setProgressRange(0, scheduled);
        progress.setProgressValueAndText(++completed, folder.dirName());
    }
    return base;
}
}

CatalogRecord CatalogStore::createCatalog(const CatalogRecord &request, QPromise<CatalogRecord> &progress,
                                           const VolumeOptions &options)
{
    QV_TRACE(IndexCatalog);
    CatalogRecord result{.name = request.name, .path = request.path};
    const QFileInfo root(request.path);
    if (request.path.isEmpty() || !root.isDir() || !root.isReadable() || !m_db.transaction())
        return result;
    auto rollback = qScopeGuard([&] { m_db.rollback(); });
    const auto now = QDateTime::currentDateTime();
    QSqlQuery query(m_db);
    if (!query.prepare("INSERT INTO t_catalogs (name,path,created_at,updated_at) VALUES (?,?,?,?)")
        || !execute(query, {request.name, QDir::toNativeSeparators(request.path), now, now}))
        return result;

    const int id = query.lastInsertId().toInt();
    CatalogWriter writer(m_db, id);
    if (!writer.prepare())
        return result;
    const int base = indexTree(request.path, writer, progress, options);
    QV_TRACE(FinalizeCatalog);
    if (base <= 0 || progress.isCanceled()
        || !query.prepare("UPDATE t_catalogs SET basevolume_id=? WHERE id=?")
        || !execute(query, {base, id}) || !updateVolumeOrders(m_db, progress)
        || progress.isCanceled() || !m_db.commit())
        return result;

    rollback.dismiss();
    result.id = id;
    result.baseVolumeId = base;
    result.createdAt = result.updatedAt = now;
    result.created = true;
    return result;
}
