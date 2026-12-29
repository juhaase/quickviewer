#include "thumbnailmanager.h"
#include "catalog/volumescan.h"
#include <QtSql>
#include <QDebug>

#ifdef Q_OS_WIN
#include <Shlwapi.h>
#endif

#include "qc_init.h"

QString ThumbnailManager::DateTimeToIsoString(QDateTime datetime)
{
    return datetime.toString(ISO_DATETIMEFMT);
}

#ifdef Q_OS_WIN
bool ThumbnailManager::caseInsensitiveLessThanWString(const std::wstring &s1, const std::wstring &s2)
{
    return ::StrCmpLogicalW(s1.c_str(), s2.c_str()) < 0;
}
#else
bool ThumbnailManager::caseInsensitiveLessThanWString(const std::wstring &s1, const std::wstring &s2)
{
    return s1 < s2;
}
#endif

ThumbnailManager::ThumbnailManager(QObject* parent, QString dbpath)
    : QObject(parent)
    , m_db(QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString()))
    , m_catalogWatcher(this)
{
    m_db.setDatabaseName(dbpath);
    const QFileInfo file(dbpath);
    const bool needsSchema = file.size() == 0;
    if (!QDir().mkpath(file.absolutePath()) || !m_db.open()) {
        qWarning() << "Cannot open catalog:" << m_db.lastError();
        return;
    }
    if (!needsSchema)
        return;

    // Only initialize a missing or empty catalog at the resolved path.
    // The bundled schema has one transaction and uses ';' only as a statement terminator.
    QFile schema(":/databases/catalog_schema");
    if (!schema.open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot read catalog schema:" << schema.errorString();
        m_db.close();
        return;
    }
    QSqlQuery query(m_db);
    const auto statements = QString::fromUtf8(schema.readAll()).split(';', Qt::SkipEmptyParts);
    for (const auto &statement : statements) {
        if (!statement.trimmed().isEmpty() && !query.exec(statement)) {
            qWarning() << "Cannot initialize catalog:" << query.lastError();
            m_db.rollback();
            m_db.close();
            return;
        }
    }
}

ThumbnailManager::~ThumbnailManager()
{
    cancelCreateCatalogAsync();
    m_catalogWatcher.waitForFinished();
    const auto connection = m_db.connectionName();
    m_db = {};
    QSqlDatabase::removeDatabase(connection);
}

int ThumbnailManager::createVolumesFrontPageOnly(QString dirpath, int catalog_id, Progress &progress, const VolumeOptions &options)
{
    int volume_id = createVolumeInternal(dirpath, catalog_id, -1);
    if(volume_id < 0) return -1;

    QSqlQuery t_files(m_db);
    t_files.prepare("INSERT INTO t_files (volume_id,name,size,width,height,thumb_id,created_at,updated_at,alternated)"
                      " VALUES (:volume_id,:name,:size,:width,:height,:thumb_id,:created_at,:updated_at,:alternated)");
    QSqlQuery t_fileorders(m_db);
    t_fileorders.prepare("INSERT INTO t_fileorders (id,volume_id,filename_asc)"
                      " VALUES (:id,:volume_id,:filename_asc)");
    QSqlQuery t_thumbs(m_db);
    t_thumbs.prepare("INSERT INTO t_thumbnails (width,height,thumbnail,created_at)"
                       " VALUES (:width,:height,:thumbnail,:created_at)");
    QSqlQuery t_volumes(m_db);
    t_volumes.prepare("UPDATE t_volumes SET frontpage_id=:frontpage_id, thumb_id=:thumb_id WHERE id=:id");

    struct Pending {
        int id;
        QFuture<VolumeScan> scan;
    };
    QList<Pending> workers;
    const auto drain = qScopeGuard([&] {
        for (auto &job : workers)
            job.scan.cancel();
        for (auto &job : workers)
            job.scan.waitForFinished();
    });
    QSet<QString> visited{QFileInfo(dirpath).canonicalFilePath()};
    int completed = progress.future().progressValue();
    int scheduled = completed;
    auto schedule = [&](const QString &path, int id) {
        workers.append(Pending{id, QtConcurrent::run(VolumeScan::read, path, options)});
        progress.setProgressRange(0, ++scheduled);
    };
    schedule(dirpath, volume_id);
    while (!workers.isEmpty()) {
        if (progress.isCanceled())
            return -1;
        const auto current = workers.takeFirst();
        const auto v = current.scan.result();
        if (progress.isCanceled())
            return -1;
        if (!v.cover.jpeg.isEmpty()) {
            t_thumbs.bindValue(":width", v.cover.thumbnailSize.width());
            t_thumbs.bindValue(":height", v.cover.thumbnailSize.height());
            t_thumbs.bindValue(":thumbnail", v.cover.jpeg);
            t_thumbs.bindValue(":created_at", QDateTime::currentDateTime());
            if(!execInsertQuery(t_thumbs, "t_thumbs")) return -1;

            t_files.bindValue(":volume_id", current.id);
            t_files.bindValue(":name", v.cover.filename);
            t_files.bindValue(":size", v.cover.info.size());
            t_files.bindValue(":width", v.cover.imageSize.width());
            t_files.bindValue(":height", v.cover.imageSize.height());
            t_files.bindValue(":thumb_id", t_thumbs.lastInsertId());
            t_files.bindValue(":created_at", v.cover.created);
            t_files.bindValue(":updated_at", v.cover.info.lastModified());
            if(!execInsertQuery(t_files, "t_files")) return -1;

            t_fileorders.bindValue(":volume_id", current.id);
            t_fileorders.bindValue(":id", t_files.lastInsertId());
            t_fileorders.bindValue(":filename_asc", 0);
            if(!execInsertQuery(t_fileorders, "t_fileorders")) return -1;

            t_volumes.bindValue(":frontpage_id", t_files.lastInsertId());
            t_volumes.bindValue(":thumb_id", t_thumbs.lastInsertId());
            t_volumes.bindValue(":id", current.id);
            if(!execInsertQuery(t_volumes, "t_volumes")) return -1;
        }
        const QDir dir(v.path);
        for (const QString &name : v.children) {
            if (progress.isCanceled())
                return -1;
            const QString path = dir.filePath(name);
            // Match recursive viewing. An explicitly opened link is fine, but a
            // child junction can repeat a sibling or lead back to an ancestor.
            const QFileInfo entry(path);
            if (entry.isDir() && (entry.isSymLink() || entry.isJunction()))
                continue;
            const auto canonical = entry.canonicalFilePath();
            if (canonical.isEmpty() || visited.contains(canonical))
                continue;
            visited.insert(canonical);
            const int id = createVolumeInternal(path, catalog_id, current.id);
            if (id < 0)
                return -1;
            schedule(path, id);
        }
        progress.setProgressValueAndText(++completed, dir.dirName());
    }
    return volume_id;

}

int ThumbnailManager::createVolumeInternal(QString dirpath, int catalog_id, int parent_id)
{
    QFileInfo info(dirpath);
    QString realname = info.fileName();
    const auto tagged = CatalogTitle::parse(realname);

    QSqlQuery t_volumes(m_db);
    t_volumes.prepare("INSERT INTO t_volumes (name, realname, path, catalog_id, parent_id) VALUES (:name, :realname,:path,:catalog_id,:parent_id)");
    t_volumes.bindValue(":name", tagged.name);
    t_volumes.bindValue(":realname", realname);
    t_volumes.bindValue(":path", QDir::toNativeSeparators(dirpath));
    t_volumes.bindValue(":catalog_id", catalog_id);
    t_volumes.bindValue(":parent_id", parent_id);
    if(!execInsertQuery(t_volumes, "t_volumes")) return -1;
    int volume_id = t_volumes.lastInsertId().toInt();

    QSqlQuery t_tags(m_db);
    t_tags.prepare("INSERT INTO t_tags (name, type_id) VALUES (:name, :type_id)");
    QSqlQuery t_tagentries(m_db);
    t_tagentries.prepare("INSERT INTO t_volumetags (volume_id, tag_id, catalog_id) VALUES (:volume_id, :tag_id, :catalog_id)");
    for (const auto &t : tagged.tags) {
        QString tagkey = QString("%1:%2").arg(static_cast<int>(t.kind)).arg(t.name.toLower());
        if (!m_tagIds.contains(tagkey)) {
            t_tags.bindValue(":name", t.name);
            t_tags.bindValue(":type_id", static_cast<int>(t.kind));
            if(!execInsertQuery(t_tags, "t_tags")) return -1;
            m_tagIds.insert(tagkey, t_tags.lastInsertId().toInt());
        }
        t_tagentries.bindValue(":volume_id", volume_id);
        t_tagentries.bindValue(":tag_id", m_tagIds.value(tagkey));
        t_tagentries.bindValue(":catalog_id", catalog_id);
        if(!execInsertQuery(t_tagentries, "t_volumetags")) return -1;
    }

    return volume_id;
}

static bool caseInsensitiveLessThanVolumeOrder(const VolumeOrder* s1, const VolumeOrder* s2)
{
    return ThumbnailManager::caseInsensitiveLessThanWString(s1->realname, s2->realname);
}


bool ThumbnailManager::updateVolumeOrders()
{
    QSqlQuery t_volumeorders(m_db);
    t_volumeorders.prepare("DELETE FROM t_volumeorders");
    if (!execInsertQuery(t_volumeorders, "t_volumeorders")) return false;

    QSqlQuery t_volumes(m_db);
    t_volumes.prepare("SELECT id, parent_id, realname FROM t_volumes");
    if (!execInsertQuery(t_volumes, "t_volumes")) return false;

    QVector<VolumeOrder> volumes;
    {
        QList<VolumeOrder> vollist;
        while(t_volumes.next()) {
            VolumeOrder vr = {0};
            vr.id = t_volumes.value("id").toInt();
            vr.parent_id = t_volumes.value("parent_id").toInt();
            vr.realname = t_volumes.value("realname").toString().toLower().toStdWString();
            vollist.append(vr);
        }
        volumes = vollist.toVector();
    }
    QVector<VolumeOrder*> volumes_pt;
    //int sz = t_volumes.numRowsAffected();
    volumes_pt.resize(volumes.size());
    for(int i=0; i < volumes.size();i++) {
        volumes_pt[i] = &volumes[i];
    }

    std::sort(volumes_pt.begin(), volumes_pt.end(), caseInsensitiveLessThanVolumeOrder);
    t_volumeorders.prepare("INSERT INTO t_volumeorders (id,parent_id,volumename_asc)"
                      " VALUES (:id,:parent_id,:volumename_asc)");
    for(int i = 0; i < volumes_pt.size(); i++) {
        t_volumeorders.bindValue(":id", volumes_pt[i]->id);
        t_volumeorders.bindValue(":parent_id", volumes_pt[i]->parent_id);
        t_volumeorders.bindValue(":volumename_asc", i);
        if (!execInsertQuery(t_volumeorders, "t_volumeorders")) return false;
    }
    return true;
}

CatalogRecord ThumbnailManager::createCatalog(QString name, QString path, Progress &progress, const VolumeOptions &options)
{
    CatalogRecord catalog{};
    catalog.name = name;
    catalog.path = path;
    const QFileInfo root(path);
    if (path.isEmpty() || !root.isDir() || !root.isReadable() || !m_db.transaction())
        return catalog;
    auto rollback = qScopeGuard([&] { m_db.rollback(); });
    if (!loadTagIds())
        return catalog;

    catalog.created_at = catalog.updated_at = QDateTime::currentDateTime();
    QSqlQuery query(m_db);
    query.prepare("INSERT INTO t_catalogs (name,path,created_at,updated_at) VALUES (?,?,?,?)");
    query.addBindValue(name);
    query.addBindValue(QDir::toNativeSeparators(path));
    query.addBindValue(catalog.created_at);
    query.addBindValue(catalog.updated_at);
    if (!execInsertQuery(query, "t_catalogs"))
        return catalog;

    const int id = query.lastInsertId().toInt();
    const int base = createVolumesFrontPageOnly(path, id, progress, options);
    if (base <= 0 || progress.isCanceled())
        return catalog;
    query.prepare("UPDATE t_catalogs SET basevolume_id=? WHERE id=?");
    query.addBindValue(base);
    query.addBindValue(id);
    if (!execInsertQuery(query, "t_catalogs") || !updateVolumeOrders()
        || progress.isCanceled() || !m_db.commit())
        return catalog;

    rollback.dismiss();
    catalog.id = id;
    catalog.basevolume_id = base;
    catalog.created = true;
    emit catalogCreated(catalog);
    return catalog;
}

QFutureWatcher<QList<CatalogRecord>> *ThumbnailManager::createCatalogAsync(QList<CatalogRecord> newers, VolumeOptions options)
{
    if (!idleCatalogWatcher())
        return nullptr;
    m_volumesDirty = true;
    // Keep SQL, tag IDs and cover collection on the thread that owns the writer.
    // The GUI watcher receives progress through the promise. Destruction joins the job.
    m_catalogWatcher.setFuture(QtConcurrent::run(
        [this, path = m_db.databaseName(), requests = std::move(newers),
         options = std::move(options)](Progress &progress) {
            ThumbnailManager writer(nullptr, path);
            connect(&writer, &ThumbnailManager::catalogCreated, this, &ThumbnailManager::catalogCreated,
                    Qt::QueuedConnection);
            QList<CatalogRecord> results;
            for (const auto &request : requests) {
                if (progress.isCanceled())
                    break;
                results.append(writer.createCatalog(request.name, request.path, progress, options));
            }
            progress.addResult(results);
        }));
    return &m_catalogWatcher;
}

void ThumbnailManager::cancelCreateCatalogAsync()
{
    if(!m_catalogWatcher.isRunning())
        return;
    m_catalogWatcher.cancel();
}

QMap<int, CatalogRecord> ThumbnailManager::catalogs()
{
    QMap<int, CatalogRecord> result;
    QSqlQuery t_catalogs(m_db);
    t_catalogs.prepare("SELECT * FROM t_catalogs");
    if (!execInsertQuery(t_catalogs, "t_catalogs")) return result;
    while(t_catalogs.next()) {
        CatalogRecord cr{};
        cr.id = t_catalogs.value("id").toInt();
        cr.basevolume_id = t_catalogs.value("basevolume_id").toInt();
        cr.name = t_catalogs.value("name").toString();
        cr.path = t_catalogs.value("path").toString();
        cr.created_at = t_catalogs.value("created_at").toDateTime();
        cr.created = true;
        result[cr.id] = cr;
    }
    return result;
}

QList<VolumeThumbRecord> ThumbnailManager::volumes()
{
    if (!m_volumesDirty)
        return m_volumesCache;

    // A snapshot read during a write must be refreshed after the job finishes.
    const bool indexing = m_catalogWatcher.isRunning();
    QSqlQuery query(m_db);
    if (!query.exec("SELECT v.*, t.thumb_id, t.catalog_id FROM v_volumethm v "
                    "JOIN t_volumes t ON t.id=v.id ORDER BY v.realname_asc"))
        return m_volumesCache;

    QList<VolumeThumbRecord> result;
    while (query.next()) {
        VolumeThumbRecord volume{};
        volume.id = query.value("id").toInt();
        volume.name = query.value("name").toString();
        volume.nameNoCase = volume.name.toLower();
        volume.realname = query.value("realname").toString();
        volume.realnameNoCase = volume.realname.toLower();
        volume.path = query.value("path").toString();
        volume.frontpage_id = query.value("frontpage_id").toInt();
        volume.parent_id = query.value("parent_id").toInt();
        volume.thumb_id = query.value("thumb_id").toInt();
        volume.catalog_id = query.value("catalog_id").toInt();
        volume.thumbnail = query.value("thumbnail").toByteArray();
        result.append(volume);
    }
    m_volumesDirty = indexing;
    return m_volumesCache = result;
}

bool ThumbnailManager::loadTagIds()
{
    m_tagIds.clear();
    QSqlQuery query(m_db);
    if (!query.exec("SELECT id, name, type_id FROM t_tags"))
        return false;
    while (query.next()) {
        const auto key = QString("%1:%2").arg(query.value(2).toInt()).arg(query.value(1).toString().toLower());
        m_tagIds.insert(key, query.value(0).toInt());
    }
    return true;
}

QList<TagRecord> ThumbnailManager::tagsByCount()
{
    QList<TagRecord> result;
    QSqlQuery query(m_db);
    if (!query.exec("SELECT id, name, type_id, cnt FROM v_tags_by_count ORDER BY cnt DESC, id"))
        return result;
    while (query.next()) {
        TagRecord tag{query.value(1).toString(), static_cast<TagKind>(query.value(2).toInt())};
        tag.id = query.value(0).toInt();
        tag.count = query.value(3).toInt();
        result.append(tag);
    }
    return result;
}

QList<TagRecord> ThumbnailManager::getTagsFromVolumeId(int volume_id)
{
    QList<TagRecord> result;
    QSqlQuery t_tags(m_db);
    t_tags.prepare("SELECT t.id, t.name, t.type_id FROM t_tags t "
                "WHERE t.id IN (SELECT tag_id FROM t_volumetags WHERE volume_id=:volume_id)");
    t_tags.bindValue(":volume_id", volume_id);
    if(!execInsertQuery(t_tags, "t_tags")) return result;

    while(t_tags.next()) {
        TagRecord tag;
        tag.id = t_tags.value("id").toInt();
        tag.name = t_tags.value("name").toString();
        tag.kind = static_cast<TagKind>(t_tags.value("type_id").toInt());
        result << tag;
    }
    return result;
}


bool ThumbnailManager::deleteCatalog(int id)
{
    if (m_catalogWatcher.isRunning() || !m_db.transaction())
        return false;
    auto rollback = qScopeGuard([&] { m_db.rollback(); });
    const QStringList commands = {
        "DELETE FROM t_thumbnails WHERE id IN (SELECT thumb_id FROM t_files "
        "WHERE volume_id IN (SELECT id FROM t_volumes WHERE catalog_id=?))",
        "DELETE FROM t_files WHERE volume_id IN (SELECT id FROM t_volumes WHERE catalog_id=?)",
        "DELETE FROM t_fileorders WHERE volume_id IN (SELECT id FROM t_volumes WHERE catalog_id=?)",
        "DELETE FROM t_volumeorders WHERE id IN (SELECT id FROM t_volumes WHERE catalog_id=?)",
        "DELETE FROM t_volumetags WHERE catalog_id=?",
        "DELETE FROM t_volumes WHERE catalog_id=?",
        "DELETE FROM t_catalogs WHERE id=?",
    };
    for (const auto &command : commands) {
        QSqlQuery query(m_db);
        query.prepare(command);
        query.addBindValue(id);
        if (!query.exec())
            return false;
    }
    if (!m_db.commit())
        return false;
    rollback.dismiss();
    m_volumesDirty = true;
    return true;
}

bool ThumbnailManager::updateCatalogName(int id, QString name)
{
    if (m_catalogWatcher.isRunning())
        return false;
    QSqlQuery query(m_db);
    query.prepare("UPDATE t_catalogs SET name=? WHERE id=?");
    query.addBindValue(name);
    query.addBindValue(id);
    return query.exec() && query.numRowsAffected() == 1;
}

bool ThumbnailManager::deleteAllCatalogs()
{
    if (m_catalogWatcher.isRunning() || !m_db.transaction())
        return false;
    auto rollback = qScopeGuard([&] { m_db.rollback(); });
    QSqlQuery query(m_db);
    for (const auto table : {"t_thumbnails", "t_fileorders", "t_volumeorders", "t_files",
                             "t_volumetags", "t_tags", "t_volumes", "t_catalogs"}) {
        if (!query.exec(QString("DELETE FROM ") + table))
            return false;
    }
    if (!m_db.commit())
        return false;
    rollback.dismiss();
    m_volumesDirty = true;
    vacuum();
    return true;
}

void ThumbnailManager::vacuum()
{
    QSqlQuery query(m_db);
    if (!query.exec("VACUUM"))
        qDebug() << "Cannot compact catalog:" << query.lastError();
}

bool ThumbnailManager::execInsertQuery(QSqlQuery &query, const QString& tablename)
{
    if(!query.exec()) {
        qDebug() << tablename << " insert failed: " << query.lastError();
        return false;
    }
    return true;
}
