#ifndef VOLUMEMANAGER_H
#define VOLUMEMANAGER_H

#include <QtCore>
#include <QtGui>
#include <QtConcurrent>
#include <memory>
#include <optional>
#include <utility>
#include "prefetch.h"

#include "fileloaderdirectory.h"
#include "futurecache.h"
#include "volumelocation.h"
#include "imagecontent.h"
#include "qvimagemetadata.h"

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

// Owns the ordered file listing, loader and read cache for one volume.
// Only the page manager selects a page or decides when to turn a spread.
class VolumeManager : public QObject
{
    Q_OBJECT
public:
    using ImageJob = QFuture<ImageContent>;

    explicit VolumeManager(std::unique_ptr<IFileLoader> loader,
                           VolumeOptions options = VolumeOptions::current());
    ~VolumeManager();
    void enumerate();
    IFileLoader* FileLoader() { return m_loader; }

    ImageContent readImage(const QString &name);

    bool isArchive() const { return m_loader->isArchive(); }
    bool hasSubDirectories() const { return m_loader->hasSubDirectories(); }

    using Listing = FileLoaderDirectory::Listing;
    FileLoaderDirectory *directory() const { return dynamic_cast<FileLoaderDirectory *>(m_loader); }
    static Listing scanFolder(QString root, bool recursive, qvEnums::ImageSortBy order);
    bool updateFolder(Listing listing, const QSet<QString> &dirty);
    int indexOf(const QString &name) const;

    void sort(qvEnums::ImageSortBy sortBy);
    qvEnums::ImageSortBy sortOrder() const { return m_sortOrder; }
    bool setRandomOrder(bool random);

    QString getPathByFileName(const QString &name) const {
        if (isArchive())
            return VolumeLocation{m_loader->volumePath(), name}.path();
        return QDir(m_loader->realVolumePath()).absoluteFilePath(name);
    }
    QString getIndexedFileName(int idx) const;
    QString volumePath() { return m_loader->volumePath(); }
    QString realVolumePath() { return m_loader->realVolumePath(); }

    // An inactive book remembers where to resume. Reading pixels never
    // moves this bookmark or changes the page displayed by the viewer.
    void rememberPage(int index) { m_bookmark = index; }
    std::optional<int> takeBookmark() { return std::exchange(m_bookmark, std::nullopt); }
    void prefetch(int index, Prefetch mode, QSize viewport);
    QByteArray loadByteArrayByName(const QString& name) { return m_loader->getFile(name, m_mutex); }
    int size() const { return m_filelist.size(); }
    ImageContent getIndexedImageContent(int idx);

private:
    void refreshOptions();
    ImageJob loadImage(const QString &name, QSize viewport);

    std::optional<int> m_bookmark;
    qvEnums::ImageSortBy m_sortOrder = qvEnums::SortByFileName;
    QStringList m_filelist;
    QStringList m_randomfilelist;
    VolumeOptions m_options;
    QMutex m_mutex;
    FutureCache<ImageContent> m_imageCache;
    IFileLoader *m_loader;
    bool m_enumerated = false;
};

#endif // VOLUMEMANAGER_H
