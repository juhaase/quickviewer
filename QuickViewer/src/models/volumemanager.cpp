#include "volumemanager.h"
#include "viewertrace.h"
#include <algorithm>
#include "fileloader.h"
#ifdef QV_VERIFY
#include "viewermetrics.h"
#endif

VolumeManager::VolumeManager(std::unique_ptr<IFileLoader> loader, VolumeOptions options)
    : m_sortOrder(options.order)
    , m_decoder(std::move(options.decoder))
    , m_imageCache(options.imageLimit, loader->isArchive())
    , m_loader(loader.get())
{
    m_loader->setParent(this);
    loader.release(); // The volume and its reader move to the GUI thread together.
}

void VolumeManager::setRendering(const ViewerProfile::Decode &options, RasterFilter filter)
{
    // Decoder changes affect source pixels. A filter change invalidates
    // only the fitted raster, checked when preparing the requested target.
    if (m_decoder.options != options) {
        m_imageCache.clear();
        m_decoder.options = options;
    }
    m_decoder.filter = filter;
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
    sort(m_sortOrder);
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

    if (m_shuffled) {
        m_randomfilelist.removeIf([&](const QString &name) { return !listing.versions.contains(name); });
        for (const auto &name : std::as_const(listing.images))
            if (!old.versions.contains(name))
                m_randomfilelist.append(name);
    }
    m_filelist = listing.images;
    folder->setListing(std::move(listing));
    return changed;
}

void VolumeManager::sort(qvEnums::ImageSortBy sortBy)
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
    m_bookmark.reset();
    m_imageCache.clear();
}

bool VolumeManager::setRandomOrder(bool random, const QString &first)
{
    if (random == m_shuffled)
        return false;
    m_shuffled = random;
    if (random) {
        m_randomfilelist = m_filelist;
        const int pinned = first.isEmpty() ? -1 : indexOf(first);
        if (pinned >= 0)
            m_randomfilelist.swapItemsAt(0, pinned);
        std::shuffle(m_randomfilelist.begin() + (pinned >= 0), m_randomfilelist.end(),
                     *QRandomGenerator::global());
    } else {
        m_randomfilelist.clear();
    }
    // Decodes and fitted rasters are keyed by file name, not by position.
    m_bookmark.reset();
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

void VolumeManager::rememberPage(int index)
{
    m_bookmark = index;
    // Keep the resume spread, even if it alone exceeds the inactive
    // budget (one 4096 x 4096 RGBA raster). Count completed rasters only.
    const auto first = getIndexedFileName(index);
    const auto second = getIndexedFileName(index + 1);
    m_imageCache.retain(second);
    m_imageCache.retain(first);
    qint64 remaining = 64 * 1024 * 1024;
    QList<QImage> retired;
    QList<ImageJob> pending;
    for (const auto &name : m_imageCache.keys()) {
        const bool resume = name == first || name == second;
        const auto job = m_imageCache.value(name);
        if (!job.isFinished()) {
            // Evicting a running archive read here could block the UI.
            if (directory() && !resume)
                m_imageCache.remove(name);
            else
                pending.append(job);
            continue;
        }
        const auto image = job.result();
        const auto cost = image.pixels.sizeInBytes() + image.fitted.bytes();
        if (cost > remaining && !resume) {
            retired << image.pixels << image.fitted.pixels();
            m_imageCache.remove(name);
        } else {
            remaining -= cost;
        }
    }
    if (!pending.isEmpty() && !m_trimPending) {
        m_trimPending = true;
        // Account for late rasters only if the volume is still inactive.
        // A resumed or re-sorted volume has already cleared its bookmark.
        QtFuture::whenAll(pending.begin(), pending.end()).then(this, [this](const QList<ImageJob> &) {
            m_trimPending = false;
            if (m_bookmark)
                rememberPage(*m_bookmark);
        });
    }
    // Returning large raster allocations to the OS can take milliseconds.
    // Keep only pixel storage alive for the worker. Movies stay on the GUI.
    if (!retired.isEmpty()) {
        QThreadPool::globalInstance()->start([retired = std::move(retired)]() mutable {
            retired.clear();
        }, 1);
    }
}

static bool sameContents(const QString &path, QByteArrayView remaining)
{
    QFile file(path);
    if (!FileLoaderDirectory::openImage(file))
        return false;
    while (!remaining.isEmpty()) {
        const auto count = qMin<qsizetype>(remaining.size(), 256 * 1024);
        if (file.read(count) != remaining.first(count))
            return false;
        remaining.slice(count);
    }
    return file.atEnd();
}

void VolumeManager::prefetchOpening(int index, QSize viewport, const DirectoryImage &source)
{
    // Private to the opening worker until validation finishes. Start the
    // neighbors now so they can decode while we check for same-size edits.
    const auto &name = source.page.path;
    const bool reuse = !source.bytes.isEmpty() && name == getIndexedFileName(index)
            && directory()->listing().versions.value(name).first == source.bytes.size();
    if (reuse)
        m_imageCache.insert(name, QtFuture::makeReadyValueFuture(source.page));
    prefetch(index, Prefetch::Normal, viewport);
    if (reuse && !sameContents(getPathByFileName(name), source.bytes))
        m_imageCache.remove(name);
}

void VolumeManager::prefetch(int index, Prefetch mode, QSize viewport)
{
    QV_TRACE(Prefetch);
    if (!m_enumerated)
        enumerate();
    if (index < 0 || index >= size())
        return;

    const auto effect = m_decoder.filter.effect;
    if (effect >= qvEnums::UsingFixedShader && !(effect == qvEnums::Bilinear && directory()))
        viewport = {};

    // A quick return only needs the saved spread. Resume directional
    // read-ahead on the next turn instead of rebuilding a discarded window.
    const bool resuming = std::exchange(m_bookmark, std::nullopt) == index && mode == Prefetch::Normal;
    const int limit = resuming ? std::min(2, m_imageCache.capacity()) : m_imageCache.capacity();
    const bool rolling = !resuming && mode != Prefetch::Cover && mode != Prefetch::Jump && directory();
    auto offsets = prefetchOffsets(mode, limit, index, rolling ? size() : 0);
    // Protect the overlap before inserting either edge. A reversal should
    // cost one new decode, even when the most distant page changes sides.
    if (rolling && size() > limit) {
        for (int step : offsets)
            m_imageCache.retain(getIndexedFileName(index + step));
    }
    for (int step : offsets) {
        const auto name = getIndexedFileName(index + step);
        if (name.isEmpty())
            continue;
        if (mode == Prefetch::Cover) {
            m_imageCache.insert(name, QtFuture::makeReadyValueFuture(readImage(name)));
            continue;
        }
        const auto job = m_imageCache.value(name);
        const bool cached = rolling ? job.isValid() : m_imageCache.retain(name);
        if (!cached) {
            // Publish decoded pixels independently of the speculative fit.
            const int priority = step ? 0 : ImageDecoder::displayPriority;
            m_imageCache.insert(name, loadImage(name, step ? viewport : QSize{}, priority));
        } else if (step && !viewport.isEmpty() && job.isFinished()) {
            auto image = job.result();
            if (image.prefit(viewport, m_decoder.filter))
                m_imageCache.insert(name, QtFuture::makeReadyValueFuture(std::move(image)));
        }
    }
}

bool VolumeManager::changedOnDisk(const QString &name) const
{
    QV_TRACE(StatFile);
    const auto version = FileLoaderDirectory::currentVersion(getPathByFileName(name));
    return !version || directory()->listing().versions.value(name) != *version;
}

ImageContent VolumeManager::getIndexedImageContent(int idx, Read read)
{
    QV_TRACE(PageResult);
    const auto name = getIndexedFileName(idx);
    if (name.isEmpty())
        return {};
    if (read == Read::Validate && directory() && changedOnDisk(name))
        m_imageCache.remove(name);
    auto job = m_imageCache.value(name);
#ifdef QV_VERIFY
    if (read == Read::Display)
        ViewerMetrics::recordPage(job.isValid() && job.isFinished());
#endif
    if (!job.isValid()) {
        job = loadImage(name, {}, ImageDecoder::displayPriority);
        m_imageCache.insert(name, job);
    }
    QV_TRACE(AwaitPage);
    auto image = job.result();
    // Only the unsuccessful read needs a synchronous existence check.
    if (!image.fileBytes && directory() && !FileLoaderDirectory::currentVersion(getPathByFileName(name))) {
        m_imageCache.remove(name);
        return {};
    }
    return image;
}

VolumeManager::ImageJob VolumeManager::loadImage(const QString &name, QSize viewport, int priority)
{
    if (directory()) {
        // An evicted directory read can finish after the volume is gone.
        return QtConcurrent::task([file = getPathByFileName(name), name, viewport, decoder = m_decoder] {
            QV_TRACE(DirectoryJob);
            return decoder.decode(name, FileLoaderDirectory::readFile(file), viewport);
        }).withPriority(priority).spawn();
    }
    // Archive evictions wait for this read before releasing the shared reader.
    return QtConcurrent::task([this, name, viewport, decoder = m_decoder] {
        QV_TRACE(ArchiveJob);
        return decoder.decode(name, loadByteArrayByName(name), viewport);
    }).withPriority(priority).spawn();
}

ImageContent VolumeManager::readImage(const QString &name)
{
    return m_decoder.decode(name, loadByteArrayByName(name));
}
