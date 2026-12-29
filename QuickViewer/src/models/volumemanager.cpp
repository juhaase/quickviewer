#include "imageformats.h"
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

VolumeOptions VolumeOptions::current()
{
    return {qApp->MaxImagesCache(), qApp->ShowSubfolders(), qApp->ExtractSolidArchiveToTemporaryDir(),
            qApp->ImageSortBy(), qApp->Effect(), qApp->MaxTextureSize(), !qApp->DontShrinkForLargeImage(),
            qApp->UseFastDCTForJPEG(), qApp->HowToLoadSVG()};
}

VolumeManager::VolumeManager(QObject *parent, std::unique_ptr<IFileLoader> loader, PageManager *pages,
                             VolumeOptions options)
    : QObject(parent)
    , m_options(std::move(options))
    , m_imageCache(m_options.imageLimit, loader->isArchive())
    , m_loader(loader.get())
    , m_pageManager(pages)
{
    m_loader->setParent(this);
    loader.release(); // The volume and its reader move to the GUI thread together.
}

void VolumeManager::refreshOptions()
{
    if (QThread::currentThread() != qApp->thread())
        return;
    auto latest = VolumeOptions::current();
    // A changed decoder affects source pixels. A filter change only affects
    // the fitted raster, which is checked against the effect and viewport.
    if (m_options.textureLimit != latest.textureLimit || m_options.shrink != latest.shrink
            || m_options.fastDct != latest.fastDct || m_options.svg != latest.svg)
        m_imageCache.clear();
    m_options = std::move(latest);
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
    sortForReady(m_options.order);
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
    if (m_filelist.isEmpty())
        m_cnt = 0;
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

bool VolumeManager::setRandomOrder(bool random)
{
    const bool shuffled = !m_randomfilelist.isEmpty();
    if (random == shuffled || m_filelist.isEmpty())
        return false;
    if (random) {
        m_randomfilelist = m_filelist;
        std::mt19937 generator(std::random_device{}());
        std::shuffle(m_randomfilelist.begin(), m_randomfilelist.end(), generator);
    } else {
        m_randomfilelist.clear();
    }
    m_cnt = 0;
    m_imageCache.clear();
    on_ready();
    return true;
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

// The order also determines which reads survive the next scroll.
static QList<int> prefetchOffsets(VolumeManager::CacheMode mode, int capacity)
{
    QList<int> offsets;
    switch (mode) {
    case VolumeManager::Normal:
        offsets = {0, 1, 2, 3, -1, -2, 4, 5, -3, -4, 6, 7, -5, -6};
        break;
    case VolumeManager::NormalForward:
        offsets = {10, 11, 8, 9, 0, 1, 2, 3, 4, 5, 6, 7};
        offsets.removeIf([=](int step) { return step >= capacity; });
        break;
    case VolumeManager::NormalBackward:
        offsets = {-9, -10, -7, -8, 0, 1, -1, -2, -3, -4, -5, -6};
        offsets.removeIf([=](int step) { return step < 2 - capacity; });
        break;
    case VolumeManager::FastForward:
        offsets = {0, 1, 10, 11, -10, -9, 20, 21, -20, 19};
        break;
    case VolumeManager::CoverOnly:
        offsets = {0, 1};
        break;
    }
    return offsets.mid(0, capacity);
}

void VolumeManager::on_ready(QSize viewport)
{
    if (!m_enumerated)
        enumerate();
    if (m_cnt < 0 || m_cnt >= size())
        return;

    refreshOptions();
    const auto effect = m_options.effect;
    if (effect >= qvEnums::UsingFixedShader)
        viewport = {};
    else if (!viewport.isValid() && m_pageManager && QThread::currentThread() == qApp->thread())
        viewport = m_pageManager->viewportSize();

    for (int step : prefetchOffsets(m_cacheMode, m_imageCache.capacity())) {
        const auto name = getIndexedFileName(m_cnt + step);
        if (name.isEmpty())
            continue;
        if (m_cacheMode == CoverOnly) {
            m_imageCache.insert(name, QtFuture::makeReadyValueFuture(readImage(name)));
            continue;
        }
        const auto job = m_imageCache.value(name);
#ifdef QV_VERIFY
        if (!step)
            ViewerMetrics::recordPage(job.isValid() && job.isFinished());
#endif
        if (!m_imageCache.retain(name)) {
            m_imageCache.insert(name, loadImage(name, viewport));
        } else if (!viewport.isEmpty() && job.isFinished()) {
            auto image = job.result();
            if (image.Image.isNull() || image.ImportSize.isEmpty())
                continue;
            const auto target = image.BaseSize.scaled(viewport, Qt::KeepAspectRatio).expandedTo({1, 1});
            if (image.ResizedImage.size() != target || image.ResizeMode != effect) {
                m_imageCache.insert(name, QtConcurrent::run([image, viewport, effect]() mutable {
                    image.resizeToFit(viewport, effect);
                    return image;
                }));
            }
        }
    }
}

const ImageContent VolumeManager::getIndexedImageContent(int idx)
{
    const auto name = getIndexedFileName(idx);
    if (name.isEmpty())
        return {};
    refreshOptions();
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
    return m_imageCache.value(name).result();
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


static ImageContent decodeImage(const QString &path, QSize pageSize, QByteArray bytes, const VolumeOptions &options)
{
    if (bytes.isEmpty())
        return ImageContent(path, 0);
    const QSize limit(options.textureLimit, options.textureLimit);
    const bool shrink = options.shrink;
    auto format = ImageFormats::pageHint(path);
    for (;;) {
        easyexif::EXIFInfo info;
        QBuffer buffer(&bytes);

        QImageReader reader(&buffer, format);

        if (!reader.canRead()) {
            // Retry by content once. The bytes cannot change between attempts.
            if (format.isEmpty())
                return ImageContent(path, bytes.length());
            format.clear();
            continue;
        }

        if (format == "svg") {
            const QSize baseSize = reader.size();
            if (baseSize.isEmpty())
                return ImageContent(path, bytes.length());
            const QSize size = baseSize.scaled(QSize(3840, 2160), Qt::KeepAspectRatio);
            const auto &method = options.svg;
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

        if (reader.supportsAnimation()) {
            ImageContent ic(path, bytes.length());
            ic.Movie = QvMovie(bytes, format);
            ic.BaseSize = ic.ImportSize = reader.size();
            return ic;
        }

        if (format == "apng") {
            format = ImageFormats::extensions().contains("lodepng") ? "lodepng" : "png";
            continue;
        }
        // Apply the image handler's transform once, before caching, fitting
        // or copying the pixels. Keep the original camera tags for the pane.
        reader.setAutoTransform(true);
        const auto transform = reader.transformation();
        QSize baseSize = reader.size();
        if (reader.format() == ImageFormats::turboJpeg && !options.fastDct)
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
        } else if (ImageFormats::hasRawMetadata(path)) {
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
            ic.resizeToFit(pageSize, options.effect);
        return ic;
    }
}

VolumeManager::future_image VolumeManager::loadImage(const QString &name, QSize viewport)
{
    if (directory()) {
        // An evicted directory read can finish after the volume is gone.
        return QtConcurrent::run([file = getPathByFileName(name), name, viewport, options = m_options] {
            return decodeImage(name, viewport, FileLoaderDirectory::readFile(file), options);
        });
    }
    // Archive evictions wait for this read before releasing the shared reader.
    return QtConcurrent::run([this, name, viewport, options = m_options] {
        return decodeImage(name, viewport, loadByteArrayByName(name), options);
    });
}

ImageContent VolumeManager::readImage(const QString &name)
{
    refreshOptions();
    return decodeImage(name, {}, loadByteArrayByName(name), m_options);
}
