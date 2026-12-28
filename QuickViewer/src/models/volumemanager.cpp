#include <QtGui>
#include <random>
#include <QSvgRenderer>

#include "volumemanager.h"
#ifdef QV_VERIFY
#include "viewermetrics.h"
#endif
#include "ResizeHalf.h"
#include "qvapplication.h"
#include "qzimg.h"
#include "pagemanager.h"
#include "fileloader.h"
#include "svgnative/SVGDocument.h"
#include "svgnative/ports/qt/QSVGRenderer.h"

using namespace SVGNative;
static ImageContent pathThrough(ImageContent ic) { return ic; }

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
    m_volumePath = m_loader->volumePath();
    connect(&m_watcher, SIGNAL(finished()), this, SLOT(on_enmumerated()));
}

VolumeManager::~VolumeManager() {
    m_imageCache.clear();
    if(m_loader) {
        m_loader->deleteLater();
        m_loader = nullptr;
    }
}

void VolumeManager::enumerate()
{
    m_filelist = m_loader->contents();
    m_enumerated = true;
    sortForReady(qApp->ImageSortBy());
}

ImageContent VolumeManager::getImageBeforeEnmumerate(QString subfilename)
{
    m_subfilename = subfilename;
    m_currentCacheSync = VolumeManager::futureLoadImageFromFileVolume(this, subfilename, QSize());
    enumerate();
    return m_currentCacheSync;
}

void VolumeManager::on_enmumerated()
{
    // foreach(const QString& fl, m_filelist) {
    //     m_imageMetadataList << QvImageMetadata(this, fl);
    // }
    m_imageCache.insert(m_subfilename, QtConcurrent::run(pathThrough, m_currentCacheSync));
    findImageByName(m_subfilename);
    setCacheMode(VolumeManager::Normal);
    on_ready();
    m_pageManager->on_pageEnumerated();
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
    // Directory and RAR listings use native separators, ZIP and 7z use '/'.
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
            m_imageCache.insert(name, QtConcurrent::run(pathThrough, ic));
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
                const QSize resized = ic.ImportSize.scaled(viewport, Qt::KeepAspectRatio);

                if(ic.ResizedImage.size() != resized && !ic.Image.isNull()) {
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

void VolumeManager::moveToThread(QThread *targetThread)
{
    QObject::moveToThread(targetThread);
    m_loader->moveToThread(targetThread);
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


static QZimg::FilterMode ShaderEffect2FilterMode(qvEnums::ShaderEffect effect)
{
    switch (effect) {
    case qvEnums::CpuBicubic: return QZimg::ResizeBicubic;
    case qvEnums::CpuSpline16: return QZimg::ResizeSpline16;
    case qvEnums::CpuSpline36: return QZimg::ResizeSpline36;
    case qvEnums::CpuLanczos3: return QZimg::ResizeLanczos3;
    case qvEnums::BilinearAndCpuBicubic: return QZimg::ResizeBicubic;
    case qvEnums::BilinearAndCpuSpline16: return QZimg::ResizeSpline16;
    case qvEnums::BilinearAndCpuSpline36: return QZimg::ResizeSpline36;
    case qvEnums::BilinearAndCpuLanczos: return QZimg::ResizeLanczos3;
    default:return QZimg::ResizeBicubic;
    }
}
static ImageContent loadWithSpecifiedFormat(QString path, QSize pageSize, QByteArray bytes, QString aformat, uint loopcount)
{
    for(;;) {
        int maxTextureSize = qApp->MaxTextureSize();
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
        // turbjpeg can turbo rescaling when loading
        // Apply the image handler's transform once, before caching, fitting
        // or copying the pixels. Keep the original camera tags for the pane.
        reader.setAutoTransform(true);
        const auto transform = reader.transformation();
        QSize baseSize = reader.size();
        QSize loadingSize = baseSize;
        // qrawspeed plugin can also load rescaled raw images(using built in thumbnail),
        // but usualy thumbnails are too small, so we don't use
        if(reader.format() == TURBO_JPEG_FMT) {
            if(!qApp->UseFastDCTForJPEG())
                reader.setQuality(0);
            while(loadingSize.width() > maxTextureSize || loadingSize.height() > maxTextureSize)
                loadingSize = QSize((loadingSize.width()+1) >> 1,(loadingSize.height()+1) >> 1);
            reader.setScaledSize(loadingSize);
        }
        QImage src;
        ImageContent ic(path, bytes.length());
        {
            // The input is a complete in-memory snapshot. Retrying a failed
            // decoder cannot supply missing bytes and holds up prefetch and exit.
            const QImage tmp = reader.read();
            if (tmp.isNull())
                return ic;
            if(baseSize.isEmpty())
                baseSize = loadingSize = tmp.size();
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


    //    ImageContent ic(QPixmap::fromImage(src), path, baseSize, info);
        ic.BaseSize = baseSize;
        ic.Info = info;
        if(src.isNull())
            return ic;
        if(qApp->DontShrinkForLargeImage() || (src.width() <= maxTextureSize && src.height() <= maxTextureSize)) {
            ic = ImageContent(src, path, baseSize, info, bytes.length());
        } else {
            // resample for too big images
            QSize srcSizeReal = src.size();
            QImage src2;
            switch(src.depth()) {
            case 32:
                if((src.width() | 0x3) > 0) {
                    // QImage processing sometimes fails
                    for(int count = 1; ; count++) {
                        src2 = src.copy(QRect(0, 0, src.width() >> 2 << 2, src.height() >> 1 << 1));
                        if(!src2.isNull()) break;
                        qDebug() << "[2]" << path << src2 << count;
                        if(count >= 100) return ImageContent(path, bytes.length());
                        QThread::currentThread()->usleep(40000);
                    }
                    src.swap(src2);
                }
                break;
            default:
                if(src.format() != QImage::Format::Format_Grayscale8 && src.format() != QImage::Format::Format_RGB888) {
                    src = src.convertToFormat(QImage::Format::Format_RGB888);
                }
                if((src.width() | 0xF) > 0) {
                    // QImage processing sometimes fails
                    int count = 0;
                    do {
                        src2 = src.copy(QRect(0, 0, src.width() >> 4 << 4, src.height() >> 1 << 1));
                        qDebug() << "[2]" << path << src2 << count;
                        if(!src2.isNull())
                            break;
                        if(src2.isNull() && count++ < 1000) {
                            QThread::currentThread()->usleep(1000);
                            continue;
                        }
                        return ImageContent(path, bytes.length());
                    } while(1);
                    src.swap(src2);
                }
                break;
            }

            QSize srcSize = src.size();
            QSize halfSize = QSize((srcSize.width())/2, (srcSize.height())/2);

            //qDebug() << path << "[3]width:" << srcSize;
            QImage half = QImage(halfSize.width(), halfSize.height(), src.format());
            //qDebug() << path << "[2]Dest:" <<  half;

    //        qDebug() << path << src;
            ResizeHalf::FMT fmt = (ResizeHalf::FMT)(src.depth() >> 3);
            ResizeHalf resizer(fmt);
            resizer.resizeHV(half.bits(), src.bits(), src.width(), srcSize.height(), half.bytesPerLine(), src.bytesPerLine());

    //        ImageContent ic(QPixmap::fromImage(half), path, srcSizeReal, info);
            ic.Image = half;
            ic.ImportSize = half.size();
        }
        // CPU resizing before Page Viewing
        if(!pageSize.isEmpty() && !ic.Image.isNull()) {
            ic.ResizeMode = qApp->Effect();
            ic.ResizedImage = QZimg::scaled(ic.Image, pageSize, Qt::KeepAspectRatio, ShaderEffect2FilterMode(qApp->Effect()));
        }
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
    ic.ResizeMode = qApp->Effect();
    ic.ResizedImage = QZimg::scaled(ic.Image, pageSize, Qt::KeepAspectRatio, ShaderEffect2FilterMode(qApp->Effect()));
    return ic;
}

