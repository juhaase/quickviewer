#include "pagemanager.h"
#include "viewertrace.h"
#include "bookprogressmanager.h"
#include "viewerprofile.h"
#include "fileloadersubdirectory.h"
#include "volumemanagerbuilder.h"
#include <algorithm>

PageManager::PageManager(QObject *parent, const ViewerProfile &profile, BookProgressManager &progress)
    : QObject(parent)
    , m_profile(profile)
    , m_progress(progress)
    , m_volumes(m_profile.cache.volumes)
    , m_fileVolume(nullptr)
{
    // Closing or switching books can precede the queued post-paint update.
    connect(&m_progress, &BookProgressManager::aboutToSave, this, &PageManager::commitPaintedProgress);
    m_folderDetails.setSingleShot(true);
    connect(&m_folderDetails, &QTimer::timeout, this, &PageManager::publishTurn);
    m_refreshTimer.setSingleShot(true);
    connect(&m_refreshTimer, &QTimer::timeout, this, &PageManager::scanFolder);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        m_readRetries = 0;
        scheduleRefresh();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
        if (!isFolder())
            return;
        m_modified.insert(QDir::toNativeSeparators(QDir(realVolumePath()).relativeFilePath(path)));
        m_readRetries = 0;
        scheduleRefresh();
    });
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            scheduleRefresh();
    });
}

void PageManager::leaveVolume()
{
    commitPaintedProgress();
    if (m_fileVolume && !m_pages.isEmpty())
        m_fileVolume->rememberPage(m_currentPage);
    clearPages();
    m_fileVolume = nullptr;
    if (m_comparison) {
        m_comparison.reset();
        emit comparisonChanged(false);
    }
    emit listingChanged();
    m_currentPage = 0;
    m_direction = Forward;
}

int PageManager::openingIndex(const VolumeLocation &location)
{
    const auto bookmark = m_fileVolume->bookmark();
    if (!location.member.isEmpty())
        return std::max(0, m_fileVolume->indexOf(location.member));
    if (bookmark)
        return std::clamp(*bookmark, 0, size() - 1);

    // Only the GUI owner resolves saved progress. Prefer the filename
    // because new pages may have been inserted since the last session.
    if (m_profile.files.resumeReading && m_progress.contains(location.root)) {
        const auto book = m_progress.at(location.root);
        if (!book.Completed) {
            const int index = m_fileVolume->indexOf(book.CurrenPage);
            if (index >= 0)
                return index;
            if (book.Current >= 0 && book.Current < size())
                return book.Current;
        }
    }
    return 0;
}

void PageManager::resetVolume()
{
    cancelImageOpen();
    stopWatching();
    leaveVolume();
}

void PageManager::announceVolume(bool alreadyVisited)
{
    const auto path = volumePath();
    if (!alreadyVisited)
        emit volumeVisited(path);
    emit volumeChanged(path);
}

bool PageManager::activateVolume(const VolumeLocation &location, bool coverOnly)
{
    resetVolume();
    m_fileVolume = addVolumeCache(location, coverOnly, true);
    if (!m_fileVolume) {
        emit volumeChanged({});
        return false;
    }
    m_fileVolume->setRandomOrder(m_randomSlideshow || (isFolder() && m_profile.view.shuffleFolder), location.member);
    watchDirectories();
    if (isFolder())
        scheduleRefresh(); // Catch changes while this volume was inactive or opening.
    if (!size()) {
        emit volumeChanged({});
        return false;
    }
    const auto first = coverOnly ? 0 : openingIndex(location);
    announceVolume();
    return selectPage(first);
}

bool PageManager::loadVolume(const QString &path, bool allowSpread)
{
    const auto location = VolumeLocation::parse(path);
    if (!location.imageFile || (allowSpread && m_profile.view.dual))
        return activateVolume(location);

    // Reuse a ready index, but never wait for one, sort it or rebuild it
    // just to show a file whose name we already know.
    const auto job = m_volumes.value(location.root);
    auto *cached = job.isValid() && job.isFinished() ? job.result() : nullptr;
    if (cached && cached->directory() && cached->sortOrder() == m_profile.files.order
            && cached->isShuffled() == (m_profile.view.shuffleFolder || m_randomSlideshow)
            && cached->hasSubDirectories() == m_profile.files.recursive) {
        const auto index = cached->indexOf(location.member);
        if (index >= 0) {
            resetVolume();
            m_volumes.retain(location.root);
            m_fileVolume = cached;
            const QScopedValueRollback guard(m_openingSingle, true);
            const bool shown = selectPage(index);
            if (m_fileVolume != cached || openingImage())
                return shown;
            watchDirectories();
            scheduleRefresh();
            announceVolume();
            return shown;
        }
    }

    watchImageOpen(beginImageOpen(location));
    return true;
}

void PageManager::compareFolders(FolderComparison::Listing listing)
{
    if (!listing.size())
        return;
    // Reopening the dialog to change the difference scale keeps the selected pair.
    const bool same = m_comparison && m_comparison->options().left == listing.options.left
        && m_comparison->options().right == listing.options.right;
    const int first = same ? std::min(m_comparison->requested(), listing.size() - 1) : 0;
    resetVolume();
    m_comparison = std::make_unique<FolderComparison>(std::move(listing), VolumeOptions(m_profile).decoder,
                                                      m_profile.cache.images);
    connect(m_comparison.get(), &FolderComparison::ready, this,
            [this, same](int index, const FolderComparison::Panels &panels, bool refinement) {
        if (refinement && !m_pages.isEmpty()) {
            m_pages = panels;
            emit comparisonRefined();
        } else {
            const bool preserve = same && m_pages.isEmpty();
            clearPages();
            m_currentPage = index;
            for (const auto &panel : panels)
                appendPage(panel, !preserve && m_pages.isEmpty() ? m_profile.view.zoomOnChange : qvEnums::KeepZoom);
        }
        emit readyForPaint();
        emit pageChanged();
    });
    selectPage(first);
    emit comparisonChanged(true);
    emit volumeChanged({});
}

std::optional<PageManager::ImageOpen> PageManager::prepareStartupImage(const QString &path) const
{
    // Decode the original immediately. A missing viewport defers only
    // the fitted raster until the window has its final dimensions.
    if (path.isEmpty())
        return {};
    const auto location = VolumeLocation::parse(path);
    if (!location.imageFile)
        return {};
    return beginImageOpen(location);
}

PageManager::ImageOpen PageManager::beginImageOpen(const VolumeLocation &location) const
{
    const auto path = QDir(location.root).absoluteFilePath(location.member);
    const auto decoder = VolumeOptions(m_profile).decoder;
    return {location, QtConcurrent::task([decoder, path, name = location.member] {
        return decoder.readFile(path, name);
    }).withPriority(ImageDecoder::displayPriority).spawn(), decoder.options};
}

void PageManager::cancelImageOpen()
{
    m_afterOpen.clear();
    if (auto *opening = std::exchange(m_latestOpen, nullptr))
        opening->stop.request_stop();
    if (m_read) {
        auto *read = std::exchange(m_read, nullptr);
        read->disconnect(this);
        read->cancel();
        read->deleteLater();
    }
}

void PageManager::watchImageOpen(ImageOpen image)
{
    cancelImageOpen();
    stopWatching();
    if (m_comparison)
        leaveVolume();
    m_read = new QFutureWatcher<DirectoryImage>(this);
    connect(m_read, &QFutureWatcherBase::finished, this,
            [this, location = std::move(image.location), options = std::move(image.options)] {
        auto *read = m_read;
        read->deleteLater();
        auto source = read->future().takeResult();
        if (options != m_profile.decode)
            source = {};
        leaveVolume();
        if (!source.page.pixels.isNull() || !source.page.animation.isNull()) {
            m_previewRoot = location.root;
            appendPage(source.page, m_profile.view.zoomOnChange);
            emit firstImageReady();
            if (m_read == read)
                emit volumeVisited(location.root);
        }
        // The view has now painted the requested image. Only the folder
        // worker needs a sorted listing, validation and neighboring files.
        if (m_read != read)
            return;
        m_read = nullptr;
        openSiblings(location, std::move(source));
    });
    m_read->setFuture(image.job);
}

void PageManager::openSiblings(const VolumeLocation &location, DirectoryImage source)
{
    auto *opening = new FileOpen(this);
    m_fileOpens.insert(opening);
    m_latestOpen = opening;
    connect(opening, &FileOpen::finished, this, [this, opening, location] {
        m_fileOpens.remove(opening);
        opening->deleteLater();
        auto volume = opening->future().takeResult();
        if (opening != m_latestOpen)
            return;
        m_latestOpen = nullptr;
        auto *newer = volume.get();
        if (!newer) {
            activateVolume(location);
            return;
        }
        const bool resort = newer->sortOrder() != m_profile.files.order;
        if (resort)
            newer->sort(m_profile.files.order);
        m_volumes.insert(location.root, QtFuture::makeReadyValueFuture(volume.release()));
        m_fileVolume = newer;
        const bool visited = !m_previewRoot.isEmpty();
        m_previewRoot.clear();
        updateRendering();
        const bool changedOrder = newer->setRandomOrder(m_profile.view.shuffleFolder || m_randomSlideshow,
                                                        location.member);
        m_currentPage = std::max(0, newer->indexOf(location.member));
        if (resort || changedOrder)
            newer->prefetch(m_currentPage, Prefetch::Normal, prefitViewport());
        watchDirectories();
        scheduleRefresh();
        announceVolume(visited);
        rebuildSpread(true);
        emit pageChanged();
        for (auto &command : std::exchange(m_afterOpen, {}))
            command();
    });
    opening->setFuture(QtConcurrent::run([builder = VolumeManagerBuilder(location.root, VolumeOptions(m_profile)),
                                         member = location.member, viewport = prefitViewport(), source = std::move(source),
                                         stop = opening->stop.get_token()] {
        return builder.buildForAssoc(member, viewport, source, stop);
    }));
}


void PageManager::onSlideShowStarted()
{
    m_randomSlideshow = m_profile.slideshow.random;
    if (m_fileVolume && size() && m_fileVolume->setRandomOrder(m_randomSlideshow || (isFolder() && m_profile.view.shuffleFolder))) {
        emit listingChanged();
        firstPage();
    }
}

void PageManager::onSlideShowStopped()
{
    m_randomSlideshow = false;
    if (m_fileVolume && m_fileVolume->setRandomOrder(isFolder() && m_profile.view.shuffleFolder)) {
        emit listingChanged();
        firstPage();
    }
}

void PageManager::updateFolderShuffle()
{
    // An opening worker reconciles its snapshot with the latest settings.
    if (!isFolder() || openingImage())
        return;
    const auto name = currentPageName();
    if (m_fileVolume->setRandomOrder(m_profile.view.shuffleFolder || m_randomSlideshow, name) && size()) {
        emit listingChanged();
        selectPage(std::max(0, m_fileVolume->indexOf(name)));
    }
}

void PageManager::moveVolume(Direction direction)
{
    if (!m_fileVolume)
        return;
    const QFileInfo current(m_fileVolume->volumePath());
    const QDir parent = current.dir();
    // Refresh siblings when crossing a volume boundary. A cached directory
    // snapshot can otherwise miss books added since opening this one.
    const auto names = enumVolumes(parent);
    int index = names.indexOf(current.fileName());
    if (index < 0)
        return;

    const int step = direction == Forward ? 1 : -1;
    const int limit = qMax(1, (m_volumes.capacity() - 1) * 2 / 3);
    int loaded = 0;
    for (index += step; index >= 0 && index < names.size() && loaded < limit; index += step) {
        const auto path = parent.filePath(names.at(index));
        if (loaded)
            addVolumeCache({path, {}}, true, false);
        else if (!activateVolume({path, {}}, true))
            continue;
        ++loaded;
    }
}

void PageManager::turnPage(Direction direction, bool crossVolumes)
{
    if (deferNavigation(&PageManager::turnPage, direction, crossVolumes))
        return;
    const bool moved = direction == Forward ? nextPage() : prevPage();
    if (moved)
        return;
    if (crossVolumes && !m_comparison) {
        moveVolume(direction);
        if (direction == Forward)
            firstPage();
        else
            lastPage();
    } else {
        wrapFolder(direction);
    }
}

void PageManager::wrapFolder(Direction direction)
{
    if (!m_profile.view.loopFolder || (!isFolder() && !m_comparison) || size() <= navigation().shown)
        return;
    if (direction == Forward)
        firstPage();
    else
        lastPage();
}

void PageManager::reloadVolumeAfterRemoveImage()
{
    if (!isFolder())
        return;
    if (m_fileVolume->hasSubDirectories() != m_profile.files.recursive)
        activateVolume({QDir::fromNativeSeparators(volumePath()), currentPageName()});
    else
        scheduleRefresh(0);
}

void PageManager::stopWatching()
{
    m_folderDetails.stop();
    m_folderDetailsDue = false;
    m_refreshTimer.stop();
    m_modified.clear();
    m_readRetries = 0;
    // The scan uses only value arguments. Detaching its watcher prevents
    // an old folder from publishing results after an open or shutdown.
    if (m_scan) {
        m_scan->cancel();
        delete std::exchange(m_scan, nullptr);
    }
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);
}

static bool syncWatches(QFileSystemWatcher &watcher, const QStringList &old, const QStringList &wanted)
{
    if (old == wanted)
        return true;
    const QSet<QString> current(old.begin(), old.end());
    const QSet<QString> target(wanted.begin(), wanted.end());
    // On Windows files in one directory can share a notification handle.
    // Add the next page before releasing the previous one.
    const auto added = target - current;
    const bool success = added.isEmpty() || watcher.addPaths(added.values()).isEmpty();
    const auto removed = current - target;
    if (!removed.isEmpty())
        watcher.removePaths(removed.values());
    return success;
}

void PageManager::watchDirectories()
{
    if (!isFolder())
        return;
    const auto &paths = m_fileVolume->directory()->listing().directories;
    if (!syncWatches(m_watcher, m_watcher.directories(), paths))
        scheduleRefresh(2000);
}

void PageManager::watchPages()
{
    QV_TRACE(WatchFiles);
    if (!isFolder())
        return;
    QStringList paths;
    for (const auto &page : std::as_const(m_pages))
        paths.append(QDir::fromNativeSeparators(m_fileVolume->getPathByFileName(page.path)));
    // Keep a small window of recent watches. A turn back to a decoded
    // page then needs no kernel watch change. The watcher is authoritative
    // because it can drop a file on rename or deletion.
    const auto previous = m_watcher.files();
    if (!paths.isEmpty()) {
        const int limit = std::clamp(m_profile.cache.images, 2, 32);
        if (previous.size() <= limit
            && std::ranges::all_of(paths, [&](const auto &path) { return previous.contains(path); }))
            return;
        for (auto it = previous.crbegin(); it != previous.crend() && paths.size() < limit; ++it) {
            if (!paths.contains(*it))
                paths.append(*it);
        }
    }
    if (!syncWatches(m_watcher, previous, paths))
        scheduleRefresh(2000);
}

void PageManager::scheduleRefresh(int delay)
{
    if (isFolder() && !openingImage() && (!m_refreshTimer.isActive() || m_refreshTimer.remainingTime() > delay))
        m_refreshTimer.start(delay);
}

void PageManager::scanFolder()
{
    if (!isFolder() || openingImage())
        return;
    if (m_scan) {
        scheduleRefresh();
        return;
    }
    const auto order = m_profile.files.order;
    m_scan = new QFutureWatcher<VolumeManager::Listing>(this);
    connect(m_scan, &QFutureWatcherBase::finished, this, [this, order] {
        auto *scan = m_scan;
        m_scan = nullptr;
        scan->deleteLater();
        if (order != m_profile.files.order) {
            scheduleRefresh(0);
            return;
        }
        applyListing(scan->result());
    });
    m_scan->setFuture(QtConcurrent::run(VolumeManager::scanFolder, realVolumePath(),
                                        m_fileVolume->hasSubDirectories(), order));
}

void PageManager::applyListing(VolumeManager::Listing listing)
{
    // Resolve the selection when the scan completes. The user may have
    // continued navigating while the filesystem was being read.
    const int oldSize = size();
    auto selected = m_fileVolume->getIndexedFileName(m_currentPage);
    const bool pending = !m_pages.isEmpty() && selected != currentPageName();
    if (!listing.versions.contains(selected)) {
        // Skip a vanished navigation target in the requested direction.
        // When the displayed file itself disappears, prefer its successor.
        const bool backwards = pending && m_direction == Backward;
        const int step = backwards ? -1 : 1;
        for (int direction : {step, -step}) {
            for (int i = m_currentPage + direction; i >= 0 && i < oldSize; i += direction) {
                selected = m_fileVolume->getIndexedFileName(i);
                if (listing.versions.contains(selected))
                    break;
            }
            if (listing.versions.contains(selected))
                break;
        }
    }

    // In single-page mode a new neighbor only changes the page number
    // and prefetch range. Preserve the current zoom, pan and animation.
    const bool keepFrame = m_pages.size() == 1 && !m_profile.view.dual && selected == currentPageName()
            && !m_modified.contains(selected)
            && listing.versions.value(selected) == m_fileVolume->directory()->listing().versions.value(selected);
    const bool changed = m_fileVolume->updateFolder(std::move(listing), m_modified);
    m_modified.clear();
    watchDirectories();
    if (!changed) {
        watchPages();
        return;
    }
    emit listingChanged();
    if (size() == 0) {
        m_currentPage = 0;
        clearPages();
        watchPages();
        emit volumeChanged({});
        emit pageChanged();
        return;
    }
    if (oldSize == 0)
        announceVolume();
    const int index = m_fileVolume->indexOf(selected);
    m_currentPage = index < 0 ? qMin(m_currentPage, size() - 1) : index;
    updateRendering();
    m_fileVolume->prefetch(m_currentPage, Prefetch::Normal, prefitViewport());
    if (keepFrame)
        watchPages();
    else
        rebuildSpread();
    if (pending)
        bookProgress();
    emit pageChanged();
}

VolumeManager *PageManager::addVolumeCache(const VolumeLocation &location, bool onlyCover, bool immediate)
{
    const auto &pathbase = location.root;
    const auto &subfilename = location.member;
    const bool cached = m_volumes.contains(pathbase);
    if (!cached) {
        VolumeManagerBuilder builder(pathbase, VolumeOptions(m_profile));
        if (!immediate) {
            m_volumes.insert(pathbase, QtConcurrent::run([builder, onlyCover] {
                return builder.buildAsync(onlyCover);
            }));
            return nullptr;
        }
        m_volumes.insert(pathbase, QtFuture::makeReadyValueFuture(builder.build(onlyCover).release()));
    }
    QFuture<VolumeManager*> future = m_volumes.value(pathbase);
    if(!immediate && !future.isFinished())
        return nullptr;

    // Wait until the loading is complete
    VolumeManager* newer = future.result();
    if(!newer) {
        m_volumes.remove(pathbase);
        return nullptr;
    }
    // The operating system can forward an open before the directory
    // notification arrives. Never ignore a new name in a cached listing.
    if (cached && newer->directory() &&
            (m_profile.files.recursive != newer->hasSubDirectories()
             || (!subfilename.isEmpty() && newer->indexOf(subfilename) < 0))) {
        m_volumes.remove(pathbase);
        return addVolumeCache(location, onlyCover, immediate);
    }
    m_volumes.retain(pathbase);

    // An inactive or prefetched book may still have the previous menu order.
    if (immediate && newer->sortOrder() != m_profile.files.order)
        newer->sort(m_profile.files.order);

    return newer;
}

PageNavigation PageManager::navigation() const
{
    if (m_comparison)
        return {.first = m_comparison->requested(), .shown = 1, .total = size(),
                .dual = false, .coverAlone = false, .wideAlone = false};
    return {.first = m_currentPage, .shown = currentPageCount(), .total = size(),
            .dual = m_profile.view.dual, .coverAlone = m_profile.view.coverAlone,
            .wideAlone = m_profile.view.wideAlone};
}

bool PageManager::nextPage()
{
    if (deferNavigation(&PageManager::nextPage))
        return true;
    const auto position = navigation();
    return position.canAdvance() && selectPage(position.next(), Prefetch::Forward);
}

ImageContent PageManager::pageForTurn(int index)
{
    const bool dirty = !m_modified.isEmpty() && m_modified.contains(m_fileVolume->getIndexedFileName(index));
    return m_fileVolume->getIndexedImageContent(index, dirty ? VolumeManager::Read::Validate
                                                            : VolumeManager::Read::Display);
}

bool PageManager::prevPage()
{
    if (deferNavigation(&PageManager::prevPage))
        return true;
    const auto position = navigation();
    if (!position.canRetreat())
        return false;
    updateRendering();
    int previous = position.first - 1;
    if (position.canPairAt(previous - 1)
        && (!position.wideAlone || (!pageForTurn(previous).wideImage()
                                   && !pageForTurn(previous - 1).wideImage())))
        --previous;
    return selectPage(previous, Prefetch::Backward);
}

void PageManager::fastForwardPage()
{
    if (deferNavigation(&PageManager::fastForwardPage))
        return;
    if (const auto position = navigation(); position.canAdvance())
        selectPage(position.jump(pageInterval), Prefetch::Jump);
}

void PageManager::fastBackwardPage()
{
    if (deferNavigation(&PageManager::fastBackwardPage))
        return;
    if (const auto position = navigation(); position.canRetreat())
        selectPage(position.jump(-pageInterval), Prefetch::Jump);
}

bool PageManager::selectPage(int index, Prefetch mode)
{
    QV_TRACE(SelectPage);
    if (deferNavigation(&PageManager::selectPage, index, mode))
        return true;
    if (index < 0 || index >= size())
        return false;
    if (m_comparison) {
        m_comparison->select(index);
        return true;
    }
    m_turn.reset();
    m_direction = index < m_currentPage ? Backward : Forward;
    m_currentPage = index;
    updateRendering();
    rebuildSpread(false, mode);
    return true;
}

void PageManager::firstPage()
{
    selectPage(0);
}

void PageManager::lastPage()
{
    if (deferNavigation(&PageManager::lastPage))
        return;
    selectPage(size() - 1);
}

void PageManager::nextOnlyOnePage()
{
    if (deferNavigation(&PageManager::nextOnlyOnePage))
        return;
    if (const auto position = navigation(); position.canAdvance())
        selectPage(position.first + 1);
    else
        wrapFolder(Forward);
}

void PageManager::prevOnlyOnePage()
{
    if (deferNavigation(&PageManager::prevOnlyOnePage))
        return;
    if (const auto position = navigation(); position.canRetreat())
        selectPage(position.first - 1, Prefetch::Backward);
    else
        wrapFolder(Backward);
}

void PageManager::updateRendering()
{
    if (m_fileVolume)
        m_fileVolume->setRendering(m_profile.decode, m_profile.shader);
}

void PageManager::reloadCurrentPage()
{
    updateRendering();
    rebuildSpread();
    emit pageChanged();
}

void PageManager::rebuildSpread(bool opening, std::optional<Prefetch> turn)
{
    QV_TRACE(Spread);
    if (!m_fileVolume || !size())
        return;
    bool retry = false;
    auto readPage = [&](int offset) {
        const int index = m_currentPage + offset;
        auto page = turn ? pageForTurn(index) : m_fileVolume->getIndexedImageContent(index);
        if (!isFolder())
            return page;
        if (page.path.isEmpty()) {
            scheduleRefresh(0); // The target disappeared before its notification.
        } else if (page.pixels.isNull() && page.animation.isNull() && m_readRetries < 3) {
            // An editor may still be writing. Keep the last good pixels
            // for this file while retrying with fresh bytes on the timer.
            retry = true;
            m_modified.insert(page.path);
            for (const auto &old : std::as_const(m_pages))
                if (old.path == page.path && !old.pixels.isNull())
                    return old;
        }
        return page;
    };
    auto first = readPage(0);
    if (first.path.isEmpty())
        return;
    const auto position = navigation();
    ImageContent second;
    if (!m_openingSingle && position.canPairAt(position.first)
            && !(position.wideAlone && first.wideImage()))
        second = readPage(1);
    if (retry)
        scheduleRefresh(150 << m_readRetries++);
    else
        m_readRetries = 0;

    if (opening && second.path.isEmpty() && m_pages.size() == 1
        && (first.animation.sharesSource(m_pages.first().animation)
            || (!first.pixels.isNull() && first.pixels.cacheKey() == m_pages.first().pixels.cacheKey()))) {
        // Preserve the already painted page and any pending refinement.
        watchPages();
        emit readyForPaint();
        return;
    }
    const bool navigating = !m_pages.isEmpty();
    // A watcher refresh, rotation or redisplay of the same image must
    // preserve a manual zoom. Decide before discarding the previous page.
    auto zoom = m_profile.view.zoomOnChange;
    if (zoom != qvEnums::KeepZoom && navigating && m_pages.first().path == first.path)
        zoom = qvEnums::KeepZoom;
    clearPages();
    appendPage(std::move(first), zoom);
    if (!second.path.isEmpty() && !(position.wideAlone && second.wideImage()))
        appendPage(std::move(second), qvEnums::KeepZoom);
    if (turn)
        m_turn = Turn{*turn, navigating};
    else
        watchPages();
    if (m_openingSingle)
        emit firstImageReady();
    else
        emit readyForPaint();
}

void PageManager::pagePainted()
{
    if (!m_turn || m_turn->painted)
        return;
    m_turn->painted = true;
    // Return to Qt for presentation before reading progress or updating controls.
    // One callback handles the latest painted frame of a burst.
    if (!std::exchange(m_finishQueued, true))
        QMetaObject::invokeMethod(this, &PageManager::finishTurn, Qt::QueuedConnection);
}

void PageManager::commitPaintedProgress()
{
    if (m_turn && m_turn->painted && std::exchange(m_turn->saveProgress, false))
        bookProgress();
}

QSize PageManager::prefitViewport() const
{
    // Keep decoding neighbors in every mode. Only a window fit reuses a
    // window-sized raster, so avoid competing with the requested page.
    const auto &view = m_profile.view;
    return view.fitting && view.fitMode == qvEnums::FitToRect ? m_viewport : QSize();
}

void PageManager::finishTurn()
{
    m_finishQueued = false;
    if (!m_turn || !m_turn->painted)
        return;
    const auto mode = m_turn->mode;
    commitPaintedProgress();
    m_turn.reset();
    if (!m_fileVolume || openingImage())
        return;
    m_fileVolume->prefetch(m_currentPage, mode, prefitViewport());

    // Keep progress and read-ahead current, but refresh the controls and
    // verify files at most once per 60 Hz frame when scrolling a folder.
    // Do not restart the timer on every turn or long scrolls can starve it.
    if (mode != Prefetch::Normal && isFolder() && !m_folderDetailsDue) {
        if (!m_folderDetails.isActive())
            m_folderDetails.start(16);
        return;
    }
    publishTurn();
}

void PageManager::publishTurn()
{
    m_folderDetails.stop();
    // A timeout can land before the latest paint's queued completion.
    // Carry it across the paint instead of repeatedly losing a whole frame.
    m_folderDetailsDue = m_turn.has_value();
    if (m_folderDetailsDue || !m_fileVolume || openingImage() || m_pages.isEmpty())
        return;
    if (isFolder()) {
        watchPages();
        // Catch edits which arrived before the filesystem notification.
        for (const auto &page : std::as_const(m_pages)) {
            if (m_fileVolume->changedOnDisk(page.path)) {
                m_modified.insert(page.path);
                scheduleRefresh(0);
            }
        }
    }
    emit pageChanged();
}

void PageManager::appendPage(ImageContent page, qvEnums::ZoomOnChange zoom)
{
    page.startAnimation();
    const auto &visible = m_pages.emplaceBack(std::move(page));
    emit pageAdded(visible, zoom);
}

void PageManager::clearPages()
{
    m_turn.reset();
    m_previewRoot.clear();
    m_pages.clear();
    emit pagesCleared();
}

void PageManager::bookProgress()
{
    QV_TRACE(Progress);
    if (!m_fileVolume || m_pages.isEmpty() || currentPageName() != m_fileVolume->getIndexedFileName(m_currentPage))
        return;
    QString path = QDir::fromNativeSeparators(m_fileVolume->volumePath());
    BookProgress book = {
        QFileInfo(m_fileVolume->volumePath()).fileName(),
        path,
        m_fileVolume->getIndexedFileName(m_currentPage),
        m_fileVolume->size(),
        m_currentPage,
        false
    };
    if (!navigation().canAdvance()) {
        book.Completed = true;
        book.Current = 0;
    }
    m_progress.insert(path, book);
}

void PageManager::sort(qvEnums::ImageSortBy sortBy)
{
    if (m_fileVolume != nullptr) {
        m_fileVolume->sort(sortBy);
        emit listingChanged();
        firstPage();
    }
}


PageManager::~PageManager()
{
    cancelImageOpen();
    stopWatching();
    // Finish background builds before their PageManager goes away. Results
    // still waiting for delivery have not been transferred to the cache.
    for (auto *opening : std::as_const(m_fileOpens)) {
        opening->waitForFinished();
        opening->future().takeResult().reset();
        delete opening;
    }
}

QStringList PageManager::enumVolumes(const QDir &dir)
{
    QStringList folders, archives;
    folders = dir.entryList(QDir::NoDotAndDotDot | QDir::Dirs, QDir::Name);
    IFileLoader::sortFiles(folders);
    archives = dir.entryList(QDir::NoDotAndDotDot | QDir::Files, QDir::Name);
    IFileLoader::sortFiles(archives);
    return folders + archives;
}
