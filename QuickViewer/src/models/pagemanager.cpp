#include "pagemanager.h"
#include "bookprogressmanager.h"
#include "viewerprofile.h"
#include "fileloadersubdirectory.h"
#include "volumemanagerbuilder.h"

PageManager::PageManager(QObject *parent, const ViewerProfile &profile, BookProgressManager &progress)
    : QObject(parent)
    , m_profile(profile)
    , m_progress(progress)
    , m_prohibit2Pages(false)
    , m_volumes(m_profile.cache.volumes)
    , m_fileVolume(nullptr)
{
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
    if (m_fileVolume && !m_pages.isEmpty())
        m_fileVolume->rememberPage(m_currentPage);
    clearPages();
    m_fileVolume = nullptr;
    m_currentPage = 0;
    m_direction = Forward;
}

int PageManager::openingIndex(const VolumeLocation &location)
{
    const auto bookmark = m_fileVolume->takeBookmark();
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

bool PageManager::activateVolume(const VolumeLocation &location, bool coverOnly)
{
    m_latestOpen = nullptr;
    stopWatching();
    leaveVolume();
    m_fileVolume = addVolumeCache(location, coverOnly, true);
    if (!m_fileVolume) {
        emit volumeChanged({});
        return false;
    }
    watchDirectories();
    if (isFolder())
        scheduleRefresh(); // Catch changes while this volume was inactive or opening.
    if (!size()) {
        emit volumeChanged({});
        return false;
    }
    const auto first = coverOnly ? 0 : openingIndex(location);
    emit volumeChanged(m_fileVolume->volumePath());
    return selectPage(first);
}

bool PageManager::loadVolume(const QString &path, bool allowSpread)
{
    const auto location = VolumeLocation::parse(path);
    if (!location.imageFile)
        return activateVolume(location);
    if (m_volumes.contains(location.root) || (allowSpread && m_profile.view.dual)) {
        const QScopedValueRollback guard(m_prohibit2Pages, !allowSpread);
        return activateVolume(location);
    }

    // Build the volume in the background. Publish its pages and change the
    // cache only on the owning thread, and only for the latest open request.
    stopWatching();
    auto *opening = new FileOpen(this);
    m_fileOpens.insert(opening);
    m_latestOpen = opening;
    connect(opening, &FileOpen::finished, this, [this, opening, location] {
        m_fileOpens.remove(opening);
        opening->deleteLater();
        if (opening != m_latestOpen) {
            delete opening->result();
            return;
        }
        m_latestOpen = nullptr;
        auto *newer = opening->result();
        if (!newer) {
            activateVolume(location);
            return;
        }
        const bool resort = newer->sortOrder() != m_profile.files.order;
        if (resort)
            newer->sort(m_profile.files.order);
        leaveVolume();
        m_volumes.insert(location.root, opening->future());
        m_fileVolume = newer;
        updateRendering();
        m_currentPage = std::max(0, newer->indexOf(location.member));
        if (resort)
            newer->prefetch(m_currentPage, Prefetch::Normal, m_viewport);
        watchDirectories();
        scheduleRefresh();
        // Views must size their per-page state before the first paint.
        emit volumeChanged(newer->volumePath());
        rebuildSpread();
        emit pageChanged();
    });
    opening->setFuture(QtConcurrent::run([builder = VolumeManagerBuilder(location.root, VolumeOptions(m_profile)),
                                          member = location.member, viewport = m_viewport] {
        return builder.buildForAssoc(member, viewport);
    }));
    return true;
}


void PageManager::onSlideShowStarted()
{
    if (!size()) return;
    if (m_fileVolume->setRandomOrder(m_profile.slideshow.random))
        firstPage();
}

void PageManager::onSlideShowStopped()
{
    if (m_fileVolume && m_fileVolume->setRandomOrder(false))
        firstPage();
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
    const bool moved = direction == Forward ? nextPage() : prevPage();
    if (!moved && crossVolumes) {
        moveVolume(direction);
        if (direction == Forward)
            firstPage();
        else
            lastPage();
    }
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
    m_refreshTimer.stop();
    m_modified.clear();
    m_readRetries = 0;
    // The scan uses only value arguments. Detaching its watcher prevents
    // an old folder from publishing results after an open or shutdown.
    delete m_scan;
    m_scan = nullptr;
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
    if (!isFolder())
        return;
    QStringList paths;
    for (const auto &page : std::as_const(m_pages))
        paths.append(QDir::fromNativeSeparators(m_fileVolume->getPathByFileName(page.Path)));
    if (!syncWatches(m_watcher, m_watcher.files(), paths))
        scheduleRefresh(2000);
}

void PageManager::scheduleRefresh(int delay)
{
    if (isFolder() && !m_latestOpen && (!m_refreshTimer.isActive() || m_refreshTimer.remainingTime() > delay))
        m_refreshTimer.start(delay);
}

void PageManager::scanFolder()
{
    if (!isFolder() || m_latestOpen)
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
    if (size() == 0) {
        m_currentPage = 0;
        clearPages();
        watchPages();
        emit volumeChanged({});
        emit pageChanged();
        return;
    }
    if (oldSize == 0)
        emit volumeChanged(volumePath());
    const int index = m_fileVolume->indexOf(selected);
    m_currentPage = index < 0 ? qMin(m_currentPage, size() - 1) : index;
    updateRendering();
    m_fileVolume->prefetch(m_currentPage, Prefetch::Normal, m_viewport);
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

PageNavigation PageManager::navigation()
{
    return {.first = m_currentPage, .shown = currentPageCount(), .total = size(),
            .dual = m_profile.view.dual, .coverAlone = m_profile.view.coverAlone,
            .wideAlone = m_profile.view.wideAlone};
}

bool PageManager::nextPage()
{
    const auto position = navigation();
    return position.canAdvance() && selectPage(position.next(), Prefetch::Forward);
}

bool PageManager::prevPage()
{
    const auto position = navigation();
    if (!position.canRetreat())
        return false;
    updateRendering();
    int previous = position.first - 1;
    if (position.canPairAt(previous - 1)
        && (!position.wideAlone || (!m_fileVolume->getIndexedImageContent(previous).wideImage()
                                   && !m_fileVolume->getIndexedImageContent(previous - 1).wideImage())))
        --previous;
    return selectPage(previous, Prefetch::Backward);
}

void PageManager::fastForwardPage()
{
    if (const auto position = navigation(); position.canAdvance())
        selectPage(position.jump(pageInterval), Prefetch::Jump);
}

void PageManager::fastBackwardPage()
{
    if (const auto position = navigation(); position.canRetreat())
        selectPage(position.jump(-pageInterval), Prefetch::Jump);
}

bool PageManager::selectPage(int index, Prefetch mode)
{
    if (index < 0 || index >= size())
        return false;
    const bool navigating = !m_pages.isEmpty();
    m_direction = index < m_currentPage ? Backward : Forward;
    m_currentPage = index;
    updateRendering();
    m_fileVolume->prefetch(index, mode, m_viewport);
    rebuildSpread();
    if (navigating)
        bookProgress();
    emit pageChanged();
    return true;
}

void PageManager::firstPage()
{
    selectPage(0);
}

void PageManager::lastPage()
{
    selectPage(size() - 1);
}

void PageManager::nextOnlyOnePage()
{
    if (const auto position = navigation(); position.canAdvance())
        selectPage(position.first + 1);
}

void PageManager::prevOnlyOnePage()
{
    if (const auto position = navigation(); position.canRetreat())
        selectPage(position.first - 1, Prefetch::Backward);
}

void PageManager::updateRendering()
{
    if (m_fileVolume)
        m_fileVolume->setRendering(m_profile.decode, m_profile.shader.effect);
}

void PageManager::reloadCurrentPage()
{
    updateRendering();
    rebuildSpread();
    emit pageChanged();
}

void PageManager::rebuildSpread()
{
    if (!size())
        return;
    bool retry = false;
    auto readPage = [&](int offset) {
        auto page = m_fileVolume->getIndexedImageContent(m_currentPage + offset);
        if (!isFolder())
            return page;
        if (page.Path.isEmpty()) {
            scheduleRefresh(0); // The target disappeared before its notification.
        } else if (page.Image.isNull() && page.Movie.isNull() && m_readRetries < 3) {
            // An editor may still be writing. Keep the last good pixels
            // for this file while retrying with fresh bytes on the timer.
            retry = true;
            m_modified.insert(page.Path);
            for (const auto &old : std::as_const(m_pages))
                if (old.Path == page.Path && !old.Image.isNull())
                    return old;
        }
        return page;
    };
    const auto first = readPage(0);
    if (first.Path.isEmpty())
        return;
    const auto position = navigation();
    ImageContent second;
    if (!m_prohibit2Pages && position.canPairAt(position.first)
            && !(position.wideAlone && first.wideImage()))
        second = readPage(1);
    if (retry)
        scheduleRefresh(150 << m_readRetries++);
    else
        m_readRetries = 0;

    clearPages();
    addNewPage(first, true);
    if (!second.Path.isEmpty() && !(position.wideAlone && second.wideImage()))
        addNewPage(second, true);
    watchPages();
    emit readyForPaint();
}

void PageManager::addNewPage(ImageContent ic, bool pageNext)
{
    ic.startAnimation();
    if(pageNext)
        m_pages.push_back(ic);
    else
        m_pages.push_front(ic);
    emit pageAdded(ic, pageNext);
}

void PageManager::clearPages()
{
    m_pages.clear();
    emit pagesNolongerNeeded();
}

void PageManager::bookProgress()
{
    if (m_pages.isEmpty() || currentPageName() != m_fileVolume->getIndexedFileName(m_currentPage))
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
        firstPage();
    }
}


PageManager::~PageManager()
{
    stopWatching();
    // Finish background builds before their PageManager goes away. Results
    // still waiting for delivery have not been transferred to the cache.
    for (auto *opening : std::as_const(m_fileOpens)) {
        opening->waitForFinished();
        delete opening->result();
        delete opening;
    }
}

QString PageManager::currentPageNumAsString() const
{
    if(m_pages.size() == 2) {
        return QString("(%1-%2/%3)").arg(m_currentPage+1).arg(m_currentPage+2).arg(m_fileVolume->size());
    } else {
        return QString("(%1/%3)").arg(m_currentPage+1).arg(m_fileVolume->size());
    }
}

QString PageManager::pageSignage(int page) const
{
    if(m_pages.size() <= page)
        return "";
    return QString("%1 (%2/%3)")
            .arg(QDir::toNativeSeparators(m_fileVolume->getPathByFileName(m_pages[page].Path)))
            .arg(m_currentPage+1+page)
            .arg(m_fileVolume->size());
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
