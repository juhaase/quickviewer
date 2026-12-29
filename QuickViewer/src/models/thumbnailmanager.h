#ifndef THUMBNAILMANAGER_H
#define THUMBNAILMANAGER_H

#include <QObject>
#include <QSqlDatabase>
#include <QDateTime>
#include <QtConcurrent>
#include <QImage>

#include "volumemanager.h"

// t_catalogs
class CatalogRecord
{
public:
    int id;
    int basevolume_id;
    QString name;
    QString description;
    QString path;
    QDateTime created_at;
    QDateTime updated_at;
    bool created = false;
    bool operator ==(const CatalogRecord& rhs) {return id == rhs.id;}
};
Q_DECLARE_METATYPE(CatalogRecord)

class VolumeOrder
{
public:
    int id;
    int parent_id;
    std::wstring realname;
};

class VolumeThumbRecord
{
public:
    int id;
    QString name;
    QString nameNoCase;
    QString realname;
    QString realnameNoCase;
    QString path;
    int frontpage_id;
    int thumb_id;
    int parent_id;
    int catalog_id;
    QByteArray thumbnail;
    QIcon icon;
};

class TagRecord
{
public:
    int id;
    QString name;
    QString nameNoCase;
    int type_id; // (0:Normal, 1:Publisher(Author), 2:Publisher, 3:Author, 4:Rate)
    int count;
    TagRecord():id(-1), type_id(0), count(0){}
    TagRecord(QString nm, int tpid):id(-1), name(nm), type_id(tpid), count(0){}
    inline const TagRecord& operator =(const TagRecord& rhs){
        id = rhs.id;
        name = rhs.name;
        nameNoCase = rhs.nameNoCase;
        type_id = rhs.type_id;
        count = rhs.count;
        return rhs;
    }
};

class TaggedName
{
public:
    QString name;
    QString realname;
    QList<TagRecord> tags;
};

class ThumbnailManager : public QObject
{
    Q_OBJECT
public:
    ThumbnailManager(QObject* parent, QString dbpath);
    ~ThumbnailManager() override;

    /* Catalogs */
    QMap<int, CatalogRecord> catalogs();

    // Connect progress and completion before starting the job on the GUI thread.
    QFutureWatcher<QList<CatalogRecord>> *idleCatalogWatcher()
    {
        return m_catalogWatcher.isRunning() ? nullptr : &m_catalogWatcher;
    }
    QFutureWatcher<QList<CatalogRecord>>* createCatalogAsync(QList<CatalogRecord> newers, VolumeOptions options);
    void cancelCreateCatalogAsync();

    bool deleteCatalog(int id);
    bool updateCatalogName(int id, QString name);
    bool deleteAllCatalogs();

    /* Volumes */
    QList<VolumeThumbRecord> volumes();

    /* Tags */
    QList<TagRecord> tagsByCount();
    QList<TagRecord> getTagsFromVolumeId(int volume_id);

    /**
     * Sort catalog names with the same platform order used for volume records.
     */
    static bool caseInsensitiveLessThanWString(const std::wstring &s1, const std::wstring &s2);

    static QString DateTimeToIsoString(QDateTime datetime);

signals:
    void catalogCreated(CatalogRecord catalog);

private:
    QSqlDatabase m_db;
    QFutureWatcher<QList<CatalogRecord>> m_catalogWatcher;
    QList<VolumeThumbRecord> m_volumesCache;
    bool m_volumesDirty = true;
    QMap<QString, int> m_tagIds;

    bool execInsertQuery(QSqlQuery& query, const QString& tablename);
    bool loadTagIds();
    void vacuum();
    int createVolumeInternal(QString dirpath, int catalog_id, int parent_id=-1);
    bool updateVolumeOrders();

    using Progress = QPromise<QList<CatalogRecord>>;
    CatalogRecord createCatalog(QString name, QString path, Progress &progress, const VolumeOptions &options);
    int createVolumesFrontPageOnly(QString dirpath, int catalog_id, Progress &progress, const VolumeOptions &options);
};

#endif // THUMBNAILMANAGER_H
