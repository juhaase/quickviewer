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
#include "imagedecoder.h"
#include "qvimagemetadata.h"

// Captured before starting a volume or catalog job. Directory reads and
// resizes can outlive that job and must not consult mutable application state.
struct VolumeOptions
{
    int imageLimit;
    bool recursive;
    bool extractSolid;
    bool shuffleFolder;
    qvEnums::ImageSortBy order;
    ImageDecoder decoder;

    explicit VolumeOptions(const ViewerProfile &profile)
        : imageLimit(profile.cache.images), recursive(profile.files.recursive),
          extractSolid(profile.files.extractSolid), shuffleFolder(profile.view.shuffleFolder),
          order(profile.files.order),
          decoder{profile.decode, profile.shader} {}
};

// Owns the ordered file listing, loader and read cache for one volume.
// Only the page manager selects a page or decides when to turn a spread.
class VolumeManager : public QObject
{
    Q_OBJECT
public:
    using ImageJob = QFuture<ImageContent>;

    VolumeManager(std::unique_ptr<IFileLoader> loader, VolumeOptions options);
    ~VolumeManager();
    void enumerate();
    void setRendering(const ViewerProfile::Decode &options, RasterFilter filter);
    IFileLoader* FileLoader() { return m_loader; }
    const IFileLoader *FileLoader() const { return m_loader; }
    const QStringList &orderedNames() const { return m_randomfilelist.isEmpty() ? m_filelist : m_randomfilelist; }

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
    bool setRandomOrder(bool random, const QString &first = {});
    bool isShuffled() const { return m_shuffled; }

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
    void rememberPage(int index);
    std::optional<int> bookmark() const { return m_bookmark; }
    void prefetchOpening(int index, QSize viewport, const DirectoryImage &source);
    void prefetch(int index, Prefetch mode, QSize viewport);
    QByteArray loadByteArrayByName(const QString& name) { return m_loader->getFile(name); }
    int size() const { return m_filelist.size(); }
    enum class Read { Validate, Display };
    ImageContent getIndexedImageContent(int idx, Read read = Read::Validate);
    bool changedOnDisk(const QString &name) const;

private:
    ImageJob loadImage(const QString &name, QSize viewport, int priority);

    std::optional<int> m_bookmark;
    qvEnums::ImageSortBy m_sortOrder;
    QStringList m_filelist;
    QStringList m_randomfilelist;
    bool m_shuffled = false;
    ImageDecoder m_decoder;
    FutureCache<ImageContent> m_imageCache;
    IFileLoader *m_loader;
    bool m_enumerated = false;
    bool m_trimPending = false;
};

#endif // VOLUMEMANAGER_H
