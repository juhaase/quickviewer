#include "pagemanager.h"
#include "qvapplication.h"
#include "imageview.h"
#include "fileloadersubdirectory.h"
#include "volumemanagerbuilder.h"

PageManager::PageManager(QObject* parent)
    : QObject(parent)
    , m_currentPage(0)
    , m_wideImage(false)
    , m_prohibit2Pages(false)
    , m_volumes(qApp->MaxVolumesCache())
    , m_fileVolume(nullptr)
    , m_imaveView(nullptr)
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
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            scheduleRefresh();
    });
}

bool PageManager::loadVolume(QString path, bool coverOnly)
{
    m_latestOpen = nullptr;
    stopWatching();
    if(m_fileVolume && m_pages.size() == 2) {
        m_fileVolume->prevPage();
    }
    clearPages();
    m_fileVolume = nullptr;
    VolumeManager* newer = addVolumeCache(path, coverOnly, true);
    if(!newer) {
        emit volumeChanged("");
        return false;
    }
    m_fileVolume = newer;
    if (coverOnly)
        m_fileVolume->setCacheMode(VolumeManager::CoverOnly);
    m_currentPage = 0;
    watchDirectories();
    if (isFolder())
        scheduleRefresh(); // Catch changes while this volume was inactive or opening.
    if (!size()) {
        emit volumeChanged({});
        return false;
    }
    emit volumeChanged(m_fileVolume->volumePath());
    // if volume is folder and the path incluces filename, pageCount() != 0
    selectPage(coverOnly ? 0 : m_fileVolume->pageCount());
    return true;
}

bool PageManager::loadVolumeWithFile(QString path, bool prohibitProhibit2Page)
{
    QString qpath = QDir::fromNativeSeparators(path);
    QDir dir(qpath);
    dir.cdUp();
    QString pathbase = dir.canonicalPath();
    if(m_volumes.contains(pathbase) || (prohibitProhibit2Page && qApp->DualView())) {
        m_prohibit2Pages = !prohibitProhibit2Page;
        bool result = loadVolume(QString("%1::%2").arg(pathbase, QFileInfo(qpath).fileName()));
        m_prohibit2Pages = false;
        return result;
    }

    // Build the volume in the background. Publish its pages and change the
    // cache only on the owning thread, and only for the latest open request.
    stopWatching();
    auto *opening = new FileOpen(this);
    m_fileOpens.insert(opening);
    m_latestOpen = opening;
    connect(opening, &FileOpen::finished, this, [this, opening, pathbase, qpath] {
        m_fileOpens.remove(opening);
        opening->deleteLater();
        if (opening != m_latestOpen) {
            delete opening->result();
            return;
        }
        m_latestOpen = nullptr;
        auto *newer = opening->result();
        if (!newer) {
            loadVolume(QString("%1::%2").arg(pathbase, QFileInfo(qpath).fileName()));
            return;
        }
        if (newer->sortOrder() != qApp->ImageSortBy()) {
            newer->sortForReady(qApp->ImageSortBy());
            newer->findImageByName(QFileInfo(qpath).fileName());
        }
        clearPages();
        m_volumes.insert(pathbase, opening->future());
        m_fileVolume = newer;
        m_currentPage = newer->pageCount();
        watchDirectories();
        scheduleRefresh();
        // Views must size their per-page state before the first paint.
        emit volumeChanged(newer->volumePath());
        reloadCurrentPage(true);
        emit pageChanged();
    });
    opening->setFuture(QtConcurrent::run([builder = VolumeManagerBuilder(qpath, this),
                                          viewport = viewportSize()] {
        return builder.buildForAssoc(viewport);
    }));
    return true;
}


void PageManager::onSlideShowStarted()
{
    if (!size()) return;
    if (m_fileVolume->setRandomOrder(qApp->SlideShowRandomly()))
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
            addVolumeCache(path, true, false);
        else if (!loadVolume(path, true))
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
    if (m_fileVolume->hasSubDirectories() != qApp->ShowSubfolders())
        loadVolume(m_fileVolume->currentPathWithSeparator());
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
    const auto order = qApp->ImageSortBy();
    m_scan = new QFutureWatcher<VolumeManager::Listing>(this);
    connect(m_scan, &QFutureWatcherBase::finished, this, [this, order] {
        auto *scan = m_scan;
        m_scan = nullptr;
        scan->deleteLater();
        if (order != qApp->ImageSortBy()) {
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
        const bool backwards = pending && m_fileVolume->cacheMode() == VolumeManager::NormalBackward;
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
    const bool keepFrame = m_pages.size() == 1 && !qApp->DualView() && selected == currentPageName()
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
    m_fileVolume->setCacheMode(VolumeManager::Normal);
    m_fileVolume->findImageByIndex(m_currentPage);
    if (keepFrame)
        watchPages();
    else
        reloadCurrentPage();
    if (pending)
        bookProgress();
    emit pageChanged();
}

VolumeManager* PageManager::addVolumeCache(QString path, bool onlyCover, bool immediate)
{
    QString pathbase = QDir::fromNativeSeparators(VolumeManager::FullPathToVolumePath(path));
    QString subfilename = VolumeManager::FullPathToSubFilePath(path);
    const bool cached = m_volumes.contains(pathbase);
    if (!cached) {
        VolumeManagerBuilder builder(path, this);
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
    qDebug() << "addVolumeCache:newer" << newer;
    if(!newer) {
        m_volumes.remove(pathbase);
        return nullptr;
    }
    // The operating system can forward an open before the directory
    // notification arrives. Never ignore a new name in a cached listing.
    if (cached && newer->directory() &&
            (qApp->ShowSubfolders() != newer->hasSubDirectories()
             || (!subfilename.isEmpty() && newer->indexOf(subfilename) < 0))) {
        m_volumes.remove(pathbase);
        return addVolumeCache(path, onlyCover, immediate);
    }
    m_volumes.retain(pathbase);
    qDebug() << "addVolumeCache:retain";

    // An inactive or prefetched book may still have the previous menu order.
    if (immediate && newer->sortOrder() != qApp->ImageSortBy())
        newer->sortForReady(qApp->ImageSortBy());

    // Resolve progress on the GUI thread. Background cover and thumbnail
    // jobs must never read the live progress map or change the selection.
    if (!subfilename.isEmpty()) {
        newer->findImageByName(subfilename);
    } else if (!cached && !onlyCover && qApp->OpenVolumeWithProgress()
               && !newer->openedWithSpecifiedImageFile() && qApp->bookshelfManager()->contains(pathbase)) {
        const auto book = qApp->bookshelfManager()->at(pathbase);
        if (!book.Completed && !newer->findImageByName(book.CurrenPage))
            newer->findPageByIndex(book.Current);
    }
    return newer;
}

bool PageManager::nextPage()
{
    if(!size()
            || !m_fileVolume->enumerated()
            || m_fileVolume->pageCount() >= m_fileVolume->size()-1) return false;

    m_fileVolume->setCacheMode(VolumeManager::NormalForward);
    bool result = m_fileVolume->nextPage();
    if(!result) return false;

    int pageIncr = m_pages.size();
    m_currentPage += pageIncr;
    if(m_currentPage >= m_fileVolume->size() - 1)
        m_currentPage = m_fileVolume->size() - 1;


    reloadCurrentPage();
    bookProgress();
    emit pageChanged();
    return true;
}

bool PageManager::prevPage()
{
    if(!size()
            || !m_fileVolume->enumerated()
            || m_fileVolume->pageCount() < m_pages.size()) return false;

    m_fileVolume->setCacheMode(VolumeManager::NormalBackward);
    bool result = m_fileVolume->prevPage();
    if(!result) return false;
    m_currentPage--;
    if(qApp->DualView() && m_currentPage >= 1) {
        const ImageContent ic0 = m_fileVolume->getIndexedImageContent(m_currentPage);
        const ImageContent ic1 = m_fileVolume->getIndexedImageContent(m_currentPage-1);
        if(!qApp->WideImageAsOnePageInDualView() || (!ic0.wideImage() && !ic1.wideImage()))
            m_currentPage--;
    }
    if(m_currentPage < 0)
        m_currentPage = 0;

    selectPage(m_currentPage, VolumeManager::NormalBackward);
    return true;
}

void PageManager::fastForwardPage()
{
    if (size() && m_fileVolume->pageCount() < size() - 1)
        selectPage(qMin(m_currentPage + pageInterval, size() - 1), VolumeManager::FastForward);
}

void PageManager::fastBackwardPage()
{
    if (size() && m_fileVolume->pageCount() >= m_pages.size())
        selectPage(qMax(0, m_currentPage - pageInterval), VolumeManager::FastForward);
}

void PageManager::selectPage(int idx, VolumeManager::CacheMode cacheMode)
{
    if(m_fileVolume == nullptr) return;
    m_fileVolume->setCacheMode(cacheMode);
    const bool navigating = !m_pages.isEmpty();
    bool result = m_fileVolume->findPageByIndex(idx);
    if(!result) return;
    m_currentPage = idx;

    reloadCurrentPage();
    if (navigating)
        bookProgress();
    emit pageChanged();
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
    if (!size() || m_fileVolume->pageCount() >= size() - 1) return;
    m_fileVolume->setCacheMode(VolumeManager::Normal);
    if(m_pages.size() == 1) {
        m_fileVolume->nextPage();
    }
    m_currentPage++;
    if(m_currentPage >= m_fileVolume->size() - 1)
        m_currentPage = m_fileVolume->size() - 1;
    reloadCurrentPage();
    bookProgress();
    emit pageChanged();
}

void PageManager::prevOnlyOnePage()
{
    if (!size() || m_fileVolume->pageCount() < m_pages.size())
        return;
    selectPage(qMax(0, m_currentPage - 1), VolumeManager::NormalBackward);
}

void PageManager::reloadCurrentPage(bool )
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
    m_wideImage = first.wideImage();
    ImageContent second;
    if (canDualView() && !m_prohibit2Pages && !(m_currentPage == 0 && qApp->FirstImageAsOnePageInDualView())
            && m_currentPage + 1 < size()) {
        second = readPage(1);
    }
    if (retry)
        scheduleRefresh(150 << m_readRetries++);
    else
        m_readRetries = 0;

    clearPages();
    addNewPage(first, true);
    if (!second.Path.isEmpty() && (!qApp->WideImageAsOnePageInDualView() || !second.wideImage())) {
        if (m_fileVolume->pageCount() == m_currentPage)
            m_fileVolume->nextPage();
        addNewPage(second, true);
    }
    watchPages();
    emit readyForPaint();
}

void PageManager::addNewPage(ImageContent ic, bool pageNext)
{
    ic.initialize();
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

QSize PageManager::viewportSize()
{
    return m_imaveView ? m_imaveView->viewport()->size() : QSize();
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
    if(m_currentPage + m_pages.size() >= size()) {
        book.Completed = true;
        book.Current = 0;
    }
    qApp->bookshelfManager()->insert(path, book);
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
bool PageManager::canDualView() const
{
    return qApp->DualView() && !(m_wideImage && qApp->WideImageAsOnePageInDualView());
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
