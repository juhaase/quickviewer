#include "catalogstore.h"
#include "viewertrace.h"

#include <QDir>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

CatalogStore::CatalogStore(const QString &path)
    : m_db(QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString()))
{
    QV_TRACE(OpenDatabase);
    m_db.setDatabaseName(path);
    const QFileInfo file(path);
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

CatalogStore::~CatalogStore()
{
    const auto connection = m_db.connectionName();
    m_db = {};
    QSqlDatabase::removeDatabase(connection);
}

QMap<int, CatalogRecord> CatalogStore::catalogs() const
{
    QMap<int, CatalogRecord> result;
    QSqlQuery query(m_db);
    if (!query.exec("SELECT id, basevolume_id, name, path, created_at, updated_at FROM t_catalogs"))
        return result;
    while (query.next()) {
        CatalogRecord catalog{
            .id = query.value(0).toInt(),
            .baseVolumeId = query.value(1).toInt(),
            .name = query.value(2).toString(),
            .path = query.value(3).toString(),
            .createdAt = query.value(4).toDateTime(),
            .updatedAt = query.value(5).toDateTime(),
            .created = true,
        };
        result.insert(catalog.id, std::move(catalog));
    }
    return result;
}

std::optional<QList<CatalogVolume>> CatalogStore::volumes() const
{
    QSqlQuery query(m_db);
    if (!query.exec("SELECT v.id, v.parent_id, t.thumb_id, t.catalog_id, v.name, v.realname, v.path, v.thumbnail "
                    "FROM v_volumethm v JOIN t_volumes t ON t.id=v.id ORDER BY v.realname_asc"))
        return std::nullopt;

    QList<CatalogVolume> result;
    while (query.next()) {
        const auto title = query.value(4).toString();
        const auto fileName = query.value(5).toString();
        result.append(CatalogVolume{
            .id = query.value(0).toInt(),
            .parentId = query.value(1).toInt(),
            .thumbnailId = query.value(2).toInt(),
            .catalogId = query.value(3).toInt(),
            .title = title,
            .fileName = fileName,
            .foldedTitle = title.toLower(),
            .foldedFileName = fileName.toLower(),
            .path = query.value(6).toString(),
            .thumbnail = query.value(7).toByteArray(),
        });
    }
    if (query.lastError().isValid())
        return std::nullopt;
    return result;
}

QList<TagRecord> CatalogStore::tagsByCount() const
{
    QList<TagRecord> result;
    QSqlQuery query(m_db);
    if (!query.exec("SELECT name, type_id, id, cnt FROM v_tags_by_count ORDER BY cnt DESC, id"))
        return result;
    while (query.next())
        result.append(TagRecord{query.value(0).toString(), static_cast<TagKind>(query.value(1).toInt()),
                                query.value(2).toInt(), query.value(3).toInt()});
    return result;
}

QList<TagRecord> CatalogStore::tagsForVolume(int id) const
{
    QList<TagRecord> result;
    QSqlQuery query(m_db);
    query.prepare("SELECT name, type_id, id FROM t_tags "
                  "WHERE id IN (SELECT tag_id FROM t_volumetags WHERE volume_id=?)");
    query.addBindValue(id);
    if (!query.exec())
        return result;
    while (query.next())
        result.append(TagRecord{query.value(0).toString(), static_cast<TagKind>(query.value(1).toInt()),
                                query.value(2).toInt()});
    return result;
}

bool CatalogStore::deleteCatalog(int id)
{
    if (!m_db.transaction())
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
    return true;
}

bool CatalogStore::updateCatalogName(int id, const QString &name)
{
    QSqlQuery query(m_db);
    query.prepare("UPDATE t_catalogs SET name=? WHERE id=?");
    query.addBindValue(name);
    query.addBindValue(id);
    return query.exec() && query.numRowsAffected() == 1;
}

bool CatalogStore::deleteAllCatalogs()
{
    if (!m_db.transaction())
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
    if (!query.exec("VACUUM"))
        qWarning() << "Cannot compact catalog:" << query.lastError();
    return true;
}
