#ifndef THUMBNAILMANAGER_H
#define THUMBNAILMANAGER_H

#include <QObject>
#include <QSqlDatabase>
#include <QDateTime>
#include <QtConcurrent>
#include <QImage>

#include "volumemanager.h"

// t_thumbnails
class ThumbnailRecord
{
public:
    int id;
    int width;
    int height;
    QByteArray thumbnail;
    QDateTime created_at;
};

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

// t_volumes
class VolumeRecord
{
public:
    int id;
    QString name;
    QString realname;
    QString path;
    int frontpage_id;
    int thumb_id;
    int parent_id;
    int catalog_id;
};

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

class VolumeTag
{
public:
    int volume_id;
    int tag_id;
    int catalog_id;
};

// t_files
class FileRecord
{
public:
    int id;
    int volume_id;
    QString name;
    int size;
    int width;
    int height;
    int thumb_id;
    QDateTime created_at;
    QDateTime updated_at;
    QByteArray thumbnail;
};

class FileWorker
{
public:
    QString filename;
    QString filepath;
    QFileInfo info;
    QSize imagesize;
    QImage thumb;
    QByteArray thumbbytes;
    QDateTime created_at;
    int asc = -1;
    QByteArray alternated;
};

class VolumeWorker
{
public:
    QString dirpath;
    int volume_id;
    FileWorker frontPage;
    QStringList subpaths;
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
    QFutureWatcher<QList<CatalogRecord>>* createCatalogAsync(QList<CatalogRecord> newers);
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
     * @brief isImageFile check the file will be a image file
     * @param path
     * @return return true, if path of file maybe a image file
     */
    static bool isImageFile(QString path);
    /**
     * @brief isExifImageFile check the file will have exif
     * @param path
     * @return return true, if path of file maybe have exif
     */
    static bool isJpegImageFile(QString path);
    static bool isHeavyImageFile(QString path);
    /**
     * @brief fileSort sort the filenames as current sorting policy
     * @param filenames
     * @return
     */
    static void sortFiles(QStringList& filenames);
    static bool caseInsensitiveLessThan(const QString &s1, const QString &s2);
    static bool caseInsensitiveLessThanWString(const std::wstring &s1, const std::wstring &s2);

    static QString DateTimeToIsoString(QDateTime datetime);
    static QString currentDateTimeAsString();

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
    CatalogRecord createCatalog(QString name, QString path, Progress &progress);
    int createVolumesFrontPageOnly(QString dirpath, int catalog_id, Progress &progress);
    static VolumeWorker createSubVolumesConcurrent(QString dirpath, int volume_id);
    static FileWorker createFileRecord(QString filename, QString filepath, int filename_asc);
    static FileWorker createFileRecordFromArchive(QString archivePath, ImageContent& ic, int filename_asc);
};

#endif // THUMBNAILMANAGER_H
