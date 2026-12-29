#ifndef VOLUMEMANAGER_H
#define VOLUMEMANAGER_H

#include <QtCore>
#include <QtGui>
#include <QtConcurrent>
#include <memory>

#include "fileloaderdirectory.h"
#include "futurecache.h"
#include "pagecontent.h"
#include "qvimagemetadata.h"

class PageManager;
// Captured before starting a volume or catalog job. Directory reads and
// resizes can outlive that job and must not consult mutable application state.
struct VolumeOptions
{
    int imageLimit;
    bool recursive;
    bool extractSolid;
    qvEnums::ImageSortBy order;
    qvEnums::ShaderEffect effect;
    int textureLimit;
    bool shrink;
    bool fastDct;
    QString svg;

    static VolumeOptions current();
};

/**
 * @brief The VolumeManager class
 *
 * This class manages a Volume (Folder or Archive).
 * Image pre-reading is performed by the prefetch algorithm specified by CacheMode.
 * Images in Volume are listed in advance and can be opened with numbers or subpaths.
 * Prefetch and selection determine which file reads to retain.
 */
class VolumeManager : public QObject
{
    Q_OBJECT
public:
    enum CacheMode
    {
        Normal,
        NormalForward,
        NormalBackward,
        FastForward,
        CoverOnly,
    };

    typedef QFuture<ImageContent> future_image;

    VolumeManager(QObject *parent, std::unique_ptr<IFileLoader> loader, PageManager *pages,
                  VolumeOptions options = VolumeOptions::current());
    ~VolumeManager();
    void enumerate();
    bool enumerated() { return m_enumerated; }
    IFileLoader* FileLoader() { return m_loader; }

    ImageContent readImage(const QString &name);
    static QString FullPathToVolumePath(QString path);
    static QString FullPathToSubFilePath(QString path);

    bool isArchive() const { return m_loader->isArchive(); }
    bool hasSubDirectories() const { return m_loader->hasSubDirectories(); }

    using Listing = FileLoaderDirectory::Listing;
    FileLoaderDirectory *directory() const { return dynamic_cast<FileLoaderDirectory *>(m_loader); }
    static Listing scanFolder(QString root, bool recursive, qvEnums::ImageSortBy order);
    bool updateFolder(Listing listing, const QSet<QString> &dirty);
    int indexOf(const QString &name) const;

    void sort(qvEnums::ImageSortBy sortBy);
    void sortForReady(qvEnums::ImageSortBy sortBy);
    qvEnums::ImageSortBy sortOrder() const { return m_sortOrder; }
    bool setRandomOrder(bool random);

    QString currentPath() {
        return getPathByFileName(getIndexedFileName(m_cnt));
    }
    QString currentPathWithSeparator() {
        return QDir::fromNativeSeparators(volumePath()) + "::" + getIndexedFileName(m_cnt);
    }

    QString getPathByFileName(QString name) {
        if(m_loader->isArchive())
            return QString("%1::%2")
                    .arg(QDir::fromNativeSeparators(m_loader->volumePath()))
                    .arg(name);
        else
            return QDir(m_loader->realVolumePath()).absoluteFilePath(name);
    }
    QString getIndexedFileName(int idx) const;
    QString getPathByIndex(int idx) {
        if(idx < 0 || idx >= m_filelist.size())
            return "";
        return getPathByFileName(getIndexedFileName(idx));
    }
    void setCacheMode(CacheMode cachemode) { m_cacheMode = cachemode; }
    CacheMode cacheMode() const { return m_cacheMode; }


    QString volumePath() { return m_loader->volumePath(); }
    QString realVolumePath() { return m_loader->realVolumePath(); }

    bool nextPage();
    bool prevPage();
    bool findPageByIndex(int idx);

    /**
     * @brief Move to the file corresponding to the idx value specified in the file list(Max is size()-1)
     */
    bool findImageByIndex(int idx, QSize viewport = {});

    /**
     * @brief Move to the file corresponding to the file name specified in the current file list
     */
    bool findImageByName(QString name, QSize viewport = {});

    /**
     * @brief loadImageByName Reads and returns the image corresponding to the file name specified in the file list without advancing the internal counter
     */
    QByteArray loadByteArrayByName(const QString& name) { return m_loader->getFile(name, m_mutex); }
    /**
     * @brief Returns the number of pages the volume has
     */
    int size() { return m_filelist.size(); }
    /**
     * @brief on_ready Called when the application is ready. First, or the image to be displayed next and its file path are emitted
     */
    void on_ready(QSize viewport = {});
    int pageCount() { return m_cnt; }

    const ImageContent getIndexedImageContent(int idx);
    bool openedWithSpecifiedImageFile() { return m_openedWithSpecifiedImageFile; }
    void setOpenedWithSpecifiedImageFile(bool openedWithSpecifiedImageFile) { m_openedWithSpecifiedImageFile = openedWithSpecifiedImageFile; }

private:
    void refreshOptions();
    future_image loadImage(const QString &name, QSize viewport);

    int m_cnt = 0;
    qvEnums::ImageSortBy m_sortOrder = qvEnums::SortByFileName;
    QStringList m_filelist;
    QStringList m_randomfilelist;
    VolumeOptions m_options;
    QMutex m_mutex;
    FutureCache<ImageContent> m_imageCache;
    IFileLoader *m_loader;
    CacheMode m_cacheMode = Normal;
    PageManager *m_pageManager;
    bool m_enumerated = false;
    bool m_openedWithSpecifiedImageFile = false;
};

#endif // VOLUMEMANAGER_H
