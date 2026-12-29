#include <QtGui>
#include <QtSql>
#include <QDebug>
#include <QApplication>

#ifdef Q_OS_WIN
#include <Shlwapi.h>
#endif

#include "thumbnailmanager.h"
#include "qc_init.h"
#include "volumemanager.h"
#include "volumemanagerbuilder.h"

bool ThumbnailManager::isImageFile(QString path)
{
    // Cover workers can discover the first images simultaneously.
    static const auto formats = QImageReader::supportedImageFormats();
    QString lower = path.toLower();
    for (const auto &e : formats) {
        if(lower.endsWith(e))
            return true;
    }
    return false;
}

bool ThumbnailManager::isJpegImageFile(QString path)
{
    QString lower = path.toLower();
    static const QStringList formats = {"jpg", "jpeg"};
    for (const auto &e : formats) {
        if(lower.endsWith(e))
            return true;
    }
    return false;
}

bool ThumbnailManager::isHeavyImageFile(QString path)
{
    QString lower = path.toLower();
    static const QStringList formats = {"crw", "cr2", "arw", "nef", "raf", "dng"};
    for (const auto &e : formats) {
        if(lower.endsWith(e))
            return true;
    }
    return false;
}

void ThumbnailManager::sortFiles(QStringList &filenames)
{
    std::sort(filenames.begin(), filenames.end(), caseInsensitiveLessThan);
}


QString ThumbnailManager::DateTimeToIsoString(QDateTime datetime)
{
    return datetime.toString(ISO_DATETIMEFMT);
}
QString ThumbnailManager::currentDateTimeAsString()
{
    QDateTime current = QDateTime::currentDateTime();
    return DateTimeToIsoString(current);
}

#ifdef Q_OS_WIN
// Windows Filename sorting is not usual caseInsensitive, so call Win32Api
// to see https://msdn.microsoft.com/ja-jp/library/windows/desktop/bb759947(v=vs.85).aspx
bool ThumbnailManager::caseInsensitiveLessThan(const QString &s1, const QString &s2)
{
    std::wstring ss1(s1.toStdWString());
    std::wstring ss2(s2.toStdWString());
    return ::StrCmpLogicalW(ss1.c_str(), ss2.c_str()) < 0;
}

bool ThumbnailManager::caseInsensitiveLessThanWString(const std::wstring &s1, const std::wstring &s2)
{
    return ::StrCmpLogicalW(s1.c_str(), s2.c_str()) < 0;
}
#else
bool ThumbnailManager::caseInsensitiveLessThan(const QString &s1, const QString &s2)
{
    return s1.toLower() < s2.toLower();
}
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

VolumeWorker ThumbnailManager::createSubVolumesConcurrent(QString dirpath, int volume_id)
{
    VolumeWorker volume{};
    volume.dirpath = dirpath;
    volume.volume_id = volume_id;
    if (QFileInfo(dirpath).isFile()) {
        VolumeManagerBuilder builder(dirpath);
        auto cover = builder.thumbnail();
        if (!cover.Image.isNull())
            volume.frontPage = createFileRecordFromArchive(dirpath, cover, 0);
        return volume;
    }

    QDir dir(dirpath);
    volume.subpaths = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Unsorted);
    sortFiles(volume.subpaths);
    auto files = dir.entryList(QDir::Files, QDir::Unsorted);
    sortFiles(files);
    for (const auto &name : std::as_const(files)) {
        if (IFileLoader::isArchiveFile(name))
            volume.subpaths.append(name);
        else if (volume.frontPage.asc < 0 && isImageFile(name))
            volume.frontPage = createFileRecord(name, dir.filePath(name), 0);
    }
    return volume;
}

int ThumbnailManager::createVolumesFrontPageOnly(QString dirpath, int catalog_id, Progress &progress)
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

    QList<QFuture<VolumeWorker>> workers;
    const auto drain = qScopeGuard([&] {
        for (auto &job : workers)
            job.cancel();
        for (auto &job : workers)
            job.waitForFinished();
    });
    QSet<QString> visited{QFileInfo(dirpath).canonicalFilePath()};
    int completed = progress.future().progressValue();
    int scheduled = completed;
    auto schedule = [&](const QString &path, int id) {
        workers.append(QtConcurrent::run(&ThumbnailManager::createSubVolumesConcurrent, path, id));
        progress.setProgressRange(0, ++scheduled);
    };
    schedule(dirpath, volume_id);
    while (!workers.isEmpty()) {
        if (progress.isCanceled())
            return -1;
        const auto v = workers.takeFirst().result();
        if (progress.isCanceled())
            return -1;
        if (v.frontPage.asc >= 0) {
            t_thumbs.bindValue(":width", v.frontPage.thumb.width());
            t_thumbs.bindValue(":height", v.frontPage.thumb.height());
            t_thumbs.bindValue(":thumbnail", v.frontPage.thumbbytes);
            t_thumbs.bindValue(":created_at", QDateTime::currentDateTime());
            if(!execInsertQuery(t_thumbs, "t_thumbs")) return -1;

            t_files.bindValue(":volume_id", v.volume_id);
            t_files.bindValue(":name", v.frontPage.filename);
            t_files.bindValue(":size", v.frontPage.info.size());
            t_files.bindValue(":width", v.frontPage.imagesize.width());
            t_files.bindValue(":height", v.frontPage.imagesize.height());
            t_files.bindValue(":thumb_id", t_thumbs.lastInsertId());
            t_files.bindValue(":created_at", v.frontPage.created_at);
            t_files.bindValue(":updated_at", v.frontPage.info.lastModified());
            if(!execInsertQuery(t_files, "t_files")) return -1;

            t_fileorders.bindValue(":volume_id", v.volume_id);
            t_fileorders.bindValue(":id", t_files.lastInsertId());
            t_fileorders.bindValue(":filename_asc", v.frontPage.asc);
            if(!execInsertQuery(t_fileorders, "t_fileorders")) return -1;

            t_volumes.bindValue(":frontpage_id", t_files.lastInsertId());
            t_volumes.bindValue(":thumb_id", t_thumbs.lastInsertId());
            t_volumes.bindValue(":id", v.volume_id);
            if(!execInsertQuery(t_volumes, "t_volumes")) return -1;
        }
        const QDir dir(v.dirpath);
        for (const QString &name : v.subpaths) {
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
            const int id = createVolumeInternal(path, catalog_id, v.volume_id);
            if (id < 0)
                return -1;
            schedule(path, id);
        }
        progress.setProgressValueAndText(++completed, dir.dirName());
    }
    return volume_id;

}

static TaggedName realname2BookTitle(QString realname)
{
    // Extract book title from folder name
    // from: <<<(TAG1) [Publisher(Author)] book title (TAG2) (TAG3) ...>>>
    //   to: <<<[Publisher(Author)] book title>>>
    //
    // e.g. 'Star Wars - Han Solo (2017) (Digital) (newcomic.info)'
    //
    // from: <<<# [TAG1] [TAG2] [Publisher(Author)] book title (TAG2) [TAG4] ...>>>
    //   to: <<<[Publisher(Author)] book title>>>
    //
    // TAGs will save other fields

    TaggedName result;
    result.realname = realname;
    QList<QChar> parenthesis;
    parenthesis << '?';
    QStringList clist;
    QStringList tag;
    int cnt=0;
    bool NumberSign = false;
    bool authorExported = false;
    int type_id=0;
    foreach(QChar c, realname) {
        switch(c.unicode()) {
        case '#':
            if(cnt==0) {
                NumberSign = true;
                parenthesis << c;
            }
            else if(parenthesis.last() == '#')
                tag << c;
            else
                clist << c;
            break;
        case '[':
            parenthesis << c;
            if(tag.size()) {
                if(tag[0] == "[") {
                    QString publisher = tag.join("");
                    result.tags << TagRecord(publisher.mid(1, publisher.length()-2), type_id); // Normal
                } else {
                    result.tags << TagRecord(tag.join(""), type_id);
                }
                tag.clear();
            }
            type_id = NumberSign ? 0 : 2;
            tag << c;
            break;
        case ']':
            if(parenthesis.size() == 1)
                break;
            parenthesis.removeLast();
            tag << c;
            if(!NumberSign && !authorExported && tag.size()) {
                clist << tag.join("");
                QString pubauthor = tag.join("");
                result.tags << TagRecord(pubauthor.mid(1, pubauthor.length()-2), type_id); // Publisher(Author)
                type_id = 0;
                tag.clear();
                authorExported = true;
            }
            break;
        case '(':
            if(parenthesis.last() == '[' && tag.size() >= 2) {
                QString publisher = tag.join("");
                result.tags << TagRecord(publisher.mid(1), 2); // Publisher
                type_id = 1;
                tag << c;
            }
            else {
                tag.clear();
                if(parenthesis.last() == '#') {
                    parenthesis.removeLast();
                    NumberSign = false;
                }
                parenthesis << c;
            }
            break;
        case ')':
            if(parenthesis.size() == 1)
                break;
            if(parenthesis.last() == '[') {
                QString author = tag.join("");
                result.tags << TagRecord(author.mid(author.indexOf('(')+1), 3); // Author
                tag << c;
            } else {
                if(tag.size()) {
                    result.tags << TagRecord(tag.join(""), 0); // Normal
                    tag.clear();
                }
                parenthesis.removeLast();
            }
            break;
        default:
            if(parenthesis.last() == '[')
                tag << c;
            else {
                if(parenthesis.last() == '#') {
                    if(c != ' ')
                        tag << c;
                    else
                        parenthesis.removeLast();
                }
                else if (NumberSign && c != ' ' && tag.size()) {
                    // last tag will be Publisher/Author
                    QString pubauthor = tag.join("");
                    result.tags << TagRecord(pubauthor.mid(1, pubauthor.length()-2), pubauthor.indexOf("(") > 0 ? 1 : 2); // Publisher(Author)
                    clist << tag.join("") << " " << c;
                    tag.clear();
                    NumberSign = false;
                }
                else if(parenthesis.last() == '(')
                    tag << c;
                else
                    clist << c;
            }
        }
        cnt++;
    }
    result.name = clist.join("").trimmed();
    return result;
}


int ThumbnailManager::createVolumeInternal(QString dirpath, int catalog_id, int parent_id)
{
    QFileInfo info(dirpath);
    QString realname = info.fileName();
    TaggedName tagged = realname2BookTitle(realname);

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
    foreach(const TagRecord& t, tagged.tags) {
        QString tagkey = QString("%1:%2").arg(t.type_id).arg(t.name.toLower());
        if (!m_tagIds.contains(tagkey)) {
            t_tags.bindValue(":name", t.name);
            t_tags.bindValue(":type_id", t.type_id);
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

FileWorker ThumbnailManager::createFileRecord(QString filename, QString filepath, int filename_asc)
{
    FileWorker result;
    result.filename = filename;
    result.filepath = filepath;
    result.info.setFile(filepath);
    result.asc = filename_asc;
    QImageReader reader(filepath);
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if(!img.width()) {
        result.asc = -1;
        return result;
    }
    result.imagesize = img.size();

    QImage thumb = img.scaledToWidth(2*THUMB_WIDTH, Qt::FastTransformation);
    thumb = thumb.scaledToWidth(THUMB_WIDTH, Qt::SmoothTransformation);
    QBuffer thumbdat;
    thumbdat.open(QBuffer::ReadWrite);
    if(!thumb.save(&thumbdat, "JPEG", 90)) {
        result.asc = -1;
        return result;
    }
    result.thumb = thumb;
    result.thumbbytes = thumbdat.data();
    result.created_at = QDateTime::currentDateTime();

//    QBuffer alternated;
//    if(ThumbnailManager::isHeavyImageFile(filename) || img.width() > MAX_WIDTH || img.height() > MAX_HEIGHT) {
//        QDesktopWidget* desktop = QApplication::desktop();
//        QRect rect = desktop->screenGeometry();
////            qDebug() << rect;
//        QImage alter = img.scaled(rect.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
//        alternated.open(QBuffer::ReadWrite);
//        if(!alter.save(&alternated, "JPEG", 90)) {
//            return result;
//        }
//        result.alternated = alternated.data();
//    }
    return result;
}

FileWorker ThumbnailManager::createFileRecordFromArchive(QString archivePath, ImageContent &ic, int filename_asc)
{
    FileWorker result;
    result.filename = ic.Path;
    result.filepath = ic.Path;
    result.info.setFile(archivePath);
    result.asc = filename_asc;
    QImage img = ic.Image;
    if(!img.width()) {
        result.asc = -1;
        return result;
    }
    result.imagesize = img.size();

    QImage thumb = img.scaledToWidth(2*THUMB_WIDTH, Qt::FastTransformation);
    thumb = thumb.scaledToWidth(THUMB_WIDTH, Qt::SmoothTransformation);
    QBuffer thumbdat;
    thumbdat.open(QBuffer::ReadWrite);
    if(!thumb.save(&thumbdat, "JPEG", 85)) {
        result.asc = -1;
        return result;
    }
    result.thumb = thumb;
    result.thumbbytes = thumbdat.data();
    result.created_at = QDateTime::currentDateTime();
    return result;
}

CatalogRecord ThumbnailManager::createCatalog(QString name, QString path, Progress &progress)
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
    const int base = createVolumesFrontPageOnly(path, id, progress);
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

QFutureWatcher<QList<CatalogRecord>> *ThumbnailManager::createCatalogAsync(QList<CatalogRecord> newers)
{
    if (m_catalogWatcher.isRunning())
        return nullptr;
    m_volumesDirty = true;
    // Keep SQL, tag IDs and cover collection on the thread that owns the writer.
    // The GUI watcher receives progress through the promise. Destruction joins the job.
    m_catalogWatcher.setFuture(QtConcurrent::run(
        [this, path = m_db.databaseName(), requests = std::move(newers)](Progress &progress) {
            ThumbnailManager writer(nullptr, path);
            connect(&writer, &ThumbnailManager::catalogCreated, this, &ThumbnailManager::catalogCreated,
                    Qt::QueuedConnection);
            QList<CatalogRecord> results;
            for (const auto &request : requests) {
                if (progress.isCanceled())
                    break;
                results.append(writer.createCatalog(request.name, request.path, progress));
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
        TagRecord tag(query.value(1).toString(), query.value(2).toInt());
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
        tag.type_id = t_tags.value("type_id").toInt();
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
