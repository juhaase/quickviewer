#include <QtGui>
#include <random>
#include <QSvgRenderer>

#include "volumemanager.h"
#ifdef QV_VERIFY
#include "viewermetrics.h"
#endif
#include "qvapplication.h"
#include "qzimg.h"
#include "pagemanager.h"
#include "fileloader.h"
#include "svgnative/SVGDocument.h"
#include "svgnative/ports/qt/QSVGRenderer.h"

using namespace SVGNative;

VolumeManager::VolumeManager(QObject *parent, IFileLoader* loader, PageManager* pageManager)
    : QObject(parent)
    , m_cnt(0)
    , m_imageCache(qApp->MaxImagesCache(), loader->isArchive())
    , m_loader(loader)
    , m_cacheMode(CacheMode::Normal)
    , m_pageManager(pageManager)
    , m_enumerated(false)
    , m_openedWithSpecifiedImageFile(false)
{
    m_loader->setParent(this);
    m_volumePath = m_loader->volumePath();
}

VolumeManager::~VolumeManager()
{
    // Archive reads borrow the loader until their futures have completed.
    m_imageCache.clear();
}

void VolumeManager::enumerate()
{
    m_filelist = m_loader->contents();
    m_enumerated = true;
    sortForReady(qApp->ImageSortBy());
}

static void sortImages(QStringList &files, const QHash<QString, FileLoaderDirectory::Version> &versions,
                       qvEnums::ImageSortBy order)
{
    QCollator collator;
    collator.setNumericMode(true);
    std::stable_sort(files.begin(), files.end(), [&](const QString &left, const QString &right) {
        switch (order) {
        case qvEnums::SortByFileName: return collator.compare(left, right) < 0;
        case qvEnums::SortByFileNameDescending: return collator.compare(left, right) > 0;
        case qvEnums::SortByFileSize: return versions.value(left).first < versions.value(right).first;
        case qvEnums::SortByFileSizeDescending: return versions.value(left).first > versions.value(right).first;
        case qvEnums::SortByModifiedTime: return versions.value(left).second < versions.value(right).second;
        case qvEnums::SortByModifiedTimeDescending: return versions.value(left).second > versions.value(right).second;
        }
        return false;
    });
}

VolumeManager::Listing VolumeManager::scanFolder(QString root, bool recursive, qvEnums::ImageSortBy order)
{
    auto listing = FileLoaderDirectory::scan(root, recursive);
    sortImages(listing.images, listing.versions, order);
    return listing;
}

bool VolumeManager::updateFolder(Listing listing, const QSet<QString> &dirty)
{
    auto *folder = directory();
    const auto &old = folder->listing();
    bool changed = !dirty.isEmpty() || m_filelist != listing.images;
    for (const auto &name : m_imageCache.keys()) {
        if (dirty.contains(name) || !listing.versions.contains(name)
                || old.versions.value(name) != listing.versions.value(name)) {
            m_imageCache.remove(name);
            changed = true;
        }
    }

    if (!m_randomfilelist.isEmpty()) {
        m_randomfilelist.removeIf([&](const QString &name) { return !listing.versions.contains(name); });
        for (const auto &name : std::as_const(listing.images))
            if (!old.versions.contains(name))
                m_randomfilelist.append(name);
    }
    m_filelist = listing.images;
    if (m_filelist.isEmpty()) {
        m_cnt = 0;
        m_currentCache = {};
    }
    folder->setListing(std::move(listing));
    return changed;
}

void VolumeManager::sort(qvEnums::ImageSortBy sortBy)
{
    sortForReady(sortBy);
    on_ready();
}

void VolumeManager::sortForReady(qvEnums::ImageSortBy sortBy)
{
    m_sortOrder = sortBy;
    if (auto *folder = directory()) {
        sortImages(m_filelist, folder->listing().versions, sortBy);
    } else {
        QHash<QString, FileLoaderDirectory::Version> versions;
        if (sortBy != qvEnums::SortByFileName && sortBy != qvEnums::SortByFileNameDescending) {
            for (const auto &name : std::as_const(m_filelist)) {
                QvImageMetadata image(this, name);
                if (sortBy == qvEnums::SortByFileSize || sortBy == qvEnums::SortByFileSizeDescending)
                    versions[name].first = image.getFileSize();
                else
                    versions[name].second = image.getMTime().toMSecsSinceEpoch();
            }
        }
        sortImages(m_filelist, versions, sortBy);
    }
    m_cnt = 0;
    m_imageCache.clear();
}

void VolumeManager::startSlideShow()
{
    if(!qApp->SlideShowRandomly())
        return;
    m_randomfilelist = m_filelist;
    m_randomfilelist.detach();
    std::random_device rd;
    std::mt19937 g(rd());
    std::shuffle(m_randomfilelist.begin(), m_randomfilelist.end(), g);
    m_cnt = 0;
    m_imageCache.clear();
    on_ready();
}

void VolumeManager::stopSlideShow()
{
    if(!qApp->SlideShowRandomly())
        return;
    m_randomfilelist.clear();
    m_cnt = 0;
    m_imageCache.clear();
    on_ready();
}

QString VolumeManager::getIndexedFileName(int idx) const
{
    return (m_randomfilelist.isEmpty() ? m_filelist : m_randomfilelist).value(idx);
}

int VolumeManager::indexOf(const QString &name) const
{
    const auto &files = m_randomfilelist.isEmpty() ? m_filelist : m_randomfilelist;
    // Directory listings use native separators. Archived names use '/'.
    const auto native = QDir::toNativeSeparators(name);
    const int index = files.indexOf(native);
    if (index >= 0 || !isArchive())
        return index;
    return files.indexOf(QDir::fromNativeSeparators(name));
}

void VolumeManager::on_ready(QSize viewport)
{
    if(!m_enumerated)
        enumerate();
    if(m_cnt < 0 || m_cnt >= m_filelist.size())
        return;

//    qDebug() << "on_ready: m_cnt" << m_cnt;
    QList<int> offsets;
    switch(m_cacheMode) {
    case CacheMode::Normal:
        offsets = {0, 1, 2, 3, -1, -2, 4, 5, -3, -4, 6, 7, -5, -6};
        while(offsets.size() > qApp->MaxImagesCache())
            offsets.removeLast();
        break;
    case CacheMode::NormalForward:
        offsets = {10, 11, 8, 9, 0, 1, 2, 3, 4, 5, 6, 7};
        if(offsets.size() > qApp->MaxImagesCache())  {
            QMutableListIterator<int> i(offsets);
            while (i.hasNext()) {
                if (i.next() >= qApp->MaxImagesCache())
                    i.remove();
            }
        }
        break;
    case CacheMode::NormalBackward:
        offsets = {-9, -10, -7, -8, 0, 1, -1, -2, -3, -4, -5, -6};
        if(offsets.size() > qApp->MaxImagesCache())  {
            QMutableListIterator<int> i(offsets);
            while (i.hasNext()) {
                if (i.next() < -qApp->MaxImagesCache()+2)
                    i.remove();
            }
        }
        break;
    case CacheMode::FastForward:
        offsets = {0, 1, 10, 11, -10, -9, 20, 21, -20, 19};
        while(offsets.size() > qApp->MaxImagesCache())
            offsets.removeLast();
        break;
    case CacheMode::CreateThumbnail:
        m_currentCacheSync = futureLoadImageFromFileVolume(this, m_filelist[0], QSize());
        return;
    case CacheMode::CoverOnly:
        offsets = {0, 1};
        foreach (const int of, offsets) {
            int cnt = m_cnt+of;
            if(cnt < 0 || cnt >= m_filelist.size())
                continue;
            const auto name = getIndexedFileName(cnt);
            ImageContent ic = futureLoadImageFromFileVolume(this, name, QSize());
            m_imageCache.insert(name, QtFuture::makeReadyValueFuture(std::move(ic)));
        }
        return;
    default:
        break;
    }
    // File opens supply a snapshot so a worker never queries a QWidget.
    if (qApp->Effect() >= qvEnums::UsingFixedShader) {
        viewport = {};
    } else if (!viewport.isValid() && m_pageManager && QThread::currentThread() == qApp->thread()) {
        viewport = m_pageManager->viewportSize();
    }
    foreach (const int of, offsets) {
        int cnt = m_cnt+of;
        if(cnt < 0 || cnt >= m_filelist.size())
            continue;
        const auto name = getIndexedFileName(cnt);
#ifdef QV_VERIFY
        if (of == 0)
            ViewerMetrics::recordPage(m_imageCache.contains(name) && m_imageCache.object(name).isFinished());
#endif
        if (!viewport.isEmpty() && m_imageCache.contains(name) && m_imageCache.object(name).isFinished()) {
            ImageContent ic = m_imageCache.object(name).result();
            if (!ic.ImportSize.isEmpty()) {
                const QSize resized = ic.BaseSize.scaled(viewport, Qt::KeepAspectRatio).expandedTo({1, 1});

                if (!ic.Image.isNull() && (ic.ResizedImage.size() != resized || ic.ResizeMode != qApp->Effect())) {
                    qDebug() << ic.ResizedImage.size() << resized;
                    m_imageCache.insert(name, QtConcurrent::run(futureReizeImage, ic, viewport));
                }
            }
        }
        if (m_imageCache.checkShouldBeInserted(name))
            m_imageCache.insertNoChecked(name, loadImage(name, viewport));
    }
    const auto name = getIndexedFileName(m_cnt);
    if (!m_imageCache.contains(name))
        m_imageCache.insert(name, loadImage(name, viewport));
    m_currentCache = m_imageCache.object(name);
}

const ImageContent VolumeManager::getIndexedImageContent(int idx)
{
    const auto name = getIndexedFileName(idx);
    if (name.isEmpty())
        return {};
    if (auto *folder = directory()) {
        // Navigation can beat the filesystem notification, including when
        // the old pixels are already in the prefetch cache.
        const QFileInfo info(getPathByFileName(name));
        if (!info.isFile()) {
            m_imageCache.remove(name);
            return {};
        }
        if (folder->listing().versions.value(name) != FileLoaderDirectory::version(info))
            m_imageCache.remove(name);
    }
    if (!m_imageCache.contains(name))
        m_imageCache.insert(name, loadImage(name, {}));
    return m_imageCache.object(name).result();
}

bool VolumeManager::nextPage()
{
//    qDebug() << "nextPage: " << m_cnt << m_filelist.size() <<  "prevCache.size()" << m_prevCache.size() << "nextCache.size()" << m_nextCache.size();
    if(m_cnt >= m_filelist.size() - 1)
        return false;
    m_cnt++;
    on_ready();
    return true;
}

bool VolumeManager::prevPage()
{
//    qDebug() << "prevPage: " << m_cnt << m_filelist.size() <<  "prevCache.size()" << m_prevCache.size() << "nextCache.size()" << m_nextCache.size();
    if(m_cnt <= 0 || m_filelist.isEmpty())
        return false;
    m_cnt--;
    on_ready();
    return true;
}

bool VolumeManager::findPageByIndex(int idx)
{
    if(idx < 0 || idx >= m_filelist.size())
        return false;
    if(m_cnt == idx && m_imageCache.contains(getIndexedFileName(idx)))
        return true;
    m_cnt = idx;
//    bool result = findImageByIndex(idx);
    on_ready();
    return true;
}

bool VolumeManager::findImageByIndex(int idx, QSize viewport) {
    if(idx < 0 || idx >= m_filelist.size())
        return false;
    m_cnt = idx;
    on_ready(viewport);
    return true;
}

bool VolumeManager::findImageByName(QString name, QSize viewport) {
    int idx = indexOf(name);
    return findImageByIndex(idx, viewport);
}

QString VolumeManager::FullPathToVolumePath(QString path)
{
    if(!path.contains("::")) {
        return path;
    }
    return path.left(path.indexOf("::"));
}

QString VolumeManager::FullPathToSubFilePath(QString path)
{
    if(!path.contains("::")) {
        return "";
    }
    return path.mid(path.indexOf("::")+2);
}

static void parseExifTextExtents(QImage& img, easyexif::EXIFInfo& info)
{
    info.Make = img.text("Make").toStdString();
    info.Model = img.text("Model").toStdString();
    info.Orientation = img.text("Orientation").toInt();
    info.BitsPerSample = img.text("BitsPerSample").toInt();
    info.Software = img.text("Software").toStdString();
    info.DateTime = img.text("DateTime").toStdString();
    info.ExposureTime = img.text("ExposureTime").toDouble();
    info.FNumber = img.text("FNumber").toDouble();
    info.ISOSpeedRatings = img.text("ISOSpeedRatings").toInt();
    info.Flash = img.text("Flash").toInt();
    info.ImageWidth = img.text("ImageWidth").toInt();
    info.ImageHeight = img.text("ImageHeight").toInt();
}


static ImageContent loadWithSpecifiedFormat(QString path, QSize pageSize, QByteArray bytes, QString aformat, uint loopcount)
{
    for(;;) {
        const int maxTextureSize = qApp->MaxTextureSize();
        const QSize limit(maxTextureSize, maxTextureSize);
        const bool shrink = !qApp->DontShrinkForLargeImage();
        easyexif::EXIFInfo info;
        QBuffer buffer(&bytes);

        // I think the excessive normalization of recent years is really ridiculous.
        // Calling what we've traditionally called JPEG something else, like JFIF, is causing confusion for many people.
        // And it hasn't helped solve any of the problems with the JPEG file format.
        // The incompatibility with EXIF remains unresolved.
        if (aformat == "jif"
            || aformat == "jfif"
            || aformat == "jfi") {
            aformat = "jpg";
        }
        QImageReader reader(&buffer, aformat.toUtf8());

//        QElapsedTimer et_canRead; et_canRead.start();
        if(!reader.canRead()) {
            aformat = "";
            break;
        }

        if (aformat == "svg") {
            const QSize baseSize = reader.size();
            if (baseSize.isEmpty())
                return ImageContent(path, bytes.length());
            const QSize size = baseSize.scaled(QSize(3840, 2160), Qt::KeepAspectRatio);
            const auto method = qApp->HowToLoadSVG();
            QImage image;
            if (method == "imageformat") {
                reader.setScaledSize(size);
                image = reader.read();
            } else {
                image = QImage(size, QImage::Format_ARGB32);
                if (image.isNull())
                    return ImageContent(path, bytes.length());
                image.fill(Qt::transparent);
                QPainter painter(&image);
                if (method == "qtsvg") {
                    QSvgRenderer renderer(bytes);
                    if (!renderer.isValid())
                        return ImageContent(path, bytes.length());
                    renderer.render(&painter);
                } else {
                    auto renderer = std::make_shared<QSVGRenderer>();
                    auto document = SVGDocument::CreateSVGDocument(bytes.constData(), renderer);
                    if (!document)
                        return ImageContent(path, bytes.length());
                    painter.setWindow(0, 0, baseSize.width(), baseSize.height());
                    renderer->SetPainter(&painter);
                    document->Render();
                }
            }
            return ImageContent(image, path, size, info, bytes.length());
        }

//        qint64 t_canRead = et_canRead.elapsed();
//        // Emptying the format of QImageReader will get the format of the internal QImageIoHandler
//        reader.setFormat("");

//        QElapsedTimer et_supportsAnimation; et_supportsAnimation.start();
        if(reader.supportsAnimation()) {
            QvMovie movie = QvMovie(bytes, aformat.toUtf8());
            ImageContent ic(path, bytes.length());
            ic.Movie = movie;
            ic.BaseSize = ic.ImportSize = reader.size();
            return ic;
        }
//        qint64 t_supportsAnimation = et_supportsAnimation.elapsed();
//        qDebug() << path << t_canRead << t_supportsAnimation;

        if(aformat == "apng") {
            bool lodepng_exist = IFileLoader::isImageFile("lodepng");
            aformat = lodepng_exist ? "lodepng" : "png";
            break;
        }
        // Apply the image handler's transform once, before caching, fitting
        // or copying the pixels. Keep the original camera tags for the pane.
        reader.setAutoTransform(true);
        const auto transform = reader.transformation();
        QSize baseSize = reader.size();
        if (reader.format() == TURBO_JPEG_FMT && !qApp->UseFastDCTForJPEG())
            reader.setQuality(0);
        // Prefer decoder-side scaling, including the stock Qt JPEG plugin.
        if (shrink && !baseSize.isEmpty() && baseSize.boundedTo(limit) != baseSize
                && reader.supportsOption(QImageIOHandler::ScaledSize))
            reader.setScaledSize(baseSize.scaled(limit, Qt::KeepAspectRatio).expandedTo({1, 1}));

        QImage src;
        ImageContent ic(path, bytes.length());
        {
            // The input is a complete in-memory snapshot. Retrying a failed
            // decoder cannot supply missing bytes and holds up prefetch and exit.
            const QImage tmp = reader.read();
            if (tmp.isNull())
                return ic;
            if(baseSize.isEmpty())
                baseSize = tmp.size();
            src = QZimg::toPackedImage(tmp);
            if(src.isNull()) return ImageContent(path, bytes.length());
        }

        if (bytes.startsWith("\xff\xd8")) {
            if (info.parseFrom(reinterpret_cast<const unsigned char *>(bytes.constData()), bytes.size())
                    == PARSE_EXIF_SUCCESS) {
                if (!info.ImageWidth)
                    info.ImageWidth = baseSize.width();
                if (!info.ImageHeight)
                    info.ImageHeight = baseSize.height();
            }
        } else if (IFileLoader::isExifRawImageFile(path)) {
            parseExifTextExtents(src, info);
        }
        if (transform.testFlag(QImageIOHandler::TransformationRotate90))
            baseSize.transpose();

        if (shrink && src.size().boundedTo(limit) != src.size()) {
            const QSize target = src.size().scaled(limit, Qt::KeepAspectRatio).expandedTo({1, 1});
            src = src.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            if (src.isNull())
                return ic;
        }
        ic = ImageContent(src, path, baseSize, info, bytes.length());
        if (!pageSize.isEmpty())
            ic.resizeToFit(pageSize, qApp->Effect());
        return ic;
    }
    if(!loopcount)
        return ImageContent(path, bytes.length());
    return loadWithSpecifiedFormat(path, pageSize, bytes, aformat, loopcount-1);
}



static ImageContent decodeImage(const QString &path, QSize pageSize, const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return ImageContent(path, 0);
    QString aformat = IFileLoader::isExifJpegImageFile(path) && IFileLoader::isImageFile("turbojpeg")
            ? TURBO_JPEG_FMT : QFileInfo(path.toLower()).suffix();
    // extention "png" might be a apng
    if(aformat == "png" && IFileLoader::isImageFile("apng")) {
        aformat = "apng";
    }
//    if(aformat == "png") {
//        bool lodepng_exist = IFileLoader::isImageFile("lodepng");
//        aformat = lodepng_exist ? "lodepng" : "png";
//    }
    return loadWithSpecifiedFormat(path, pageSize, bytes, aformat, 5);
}

VolumeManager::future_image VolumeManager::loadImage(const QString &name, QSize viewport)
{
    if (directory()) {
        // No pointer back to the volume: an evicted read may finish after
        // the folder has been refreshed or closed.
        return QtConcurrent::run([file = getPathByFileName(name), name, viewport] {
            return decodeImage(name, viewport, FileLoaderDirectory::readFile(file));
        });
    }
    return QtConcurrent::run(futureLoadImageFromFileVolume, this, name, viewport);
}

ImageContent VolumeManager::futureLoadImageFromFileVolume(VolumeManager* volume, QString path, QSize pageSize)
{
    QElapsedTimer et_load; et_load.start();
    ImageContent ic = decodeImage(path, pageSize, volume->loadByteArrayByName(path));
    qint64 t_load = et_load.elapsed();

    qDebug() << "futureLoadImageFromFileVolume" << path << t_load << "ms, ResizedImage=" << !ic.ResizedImage.isNull();
    return ic;
}

ImageContent VolumeManager::futureReizeImage(ImageContent ic, QSize pageSize)
{
//    qDebug() << "futureReizeImage:" << ic.Path;
    ic.resizeToFit(pageSize, qApp->Effect());
    return ic;
}

