#ifndef PAGEMANAGER_H
#define PAGEMANAGER_H

#include <QtGui>
#include <functional>
#include <stop_token>
#include "foldercomparison.h"
#include "volumemanager.h"
#include "volumelocation.h"
#include "pagenavigation.h"

class BookProgressManager;
struct ViewerProfile;

class PageManager : public QObject
{
    Q_OBJECT
public:
    PageManager(QObject *parent, const ViewerProfile &profile, BookProgressManager &progress);
    ~PageManager() override;

    // Start the command-line image while the window builds its controls.
    // Only attach a watcher once the view is ready to receive page signals.
    struct ImageOpen {
        VolumeLocation location;
        QFuture<DirectoryImage> job;
        ViewerProfile::Decode options;
    };
    [[nodiscard]] std::optional<ImageOpen> prepareStartupImage(const QString &path) const;
    void watchImageOpen(ImageOpen image);

    // Volumes
    bool loadVolume(const QString &path, bool allowSpread = false);
    void compareFolders(FolderComparison::Listing listing);
    bool comparing() const { return bool(m_comparison); }
    bool comparisonDifference() const { return m_comparison && m_comparison->options().difference; }
    void setComparisonDifference(bool show) { if (m_comparison) m_comparison->setDifferenceVisible(show); }
    bool comparisonPending() const { return m_comparison && m_comparison->pending(); }
    enum Direction { Forward, Backward };
    void nextVolume() { moveVolume(Forward); }
    void prevVolume() { moveVolume(Backward); }
    void reloadVolumeAfterRemoveImage();

    // Pages
    void turnPage(Direction direction, bool crossVolumes);
    bool nextPage();
    bool prevPage();
    void fastForwardPage();
    void fastBackwardPage();
    bool selectPage(int index, Prefetch mode = Prefetch::Normal);
    PageNavigation navigation() const;
    void firstPage();
    void lastPage();
    void nextOnlyOnePage();
    void prevOnlyOnePage();
    void reloadCurrentPage();
    void clearPages();
    QSize viewportSize() const { return m_viewport; }
    void setViewportSize(QSize size) { m_viewport = size; }
    void bookProgress();
    void pagePainted();
    void sort(qvEnums::ImageSortBy sortBy);
    void updateFolderShuffle();

    bool openingImage() const { return m_read || m_latestOpen; }
    int currentPageCount() const { return m_pages.size(); }
    int currentPage() const { return m_currentPage; }
    const QVector<ImageContent> &currentPageContent() const { return m_pages; }
    QString currentPagePath(qsizetype offset = 0) const {
        if (offset < 0 || offset >= m_pages.size())
            return {};
        const auto &name = m_pages[offset].path;
        if (m_comparison)
            return QDir::toNativeSeparators(name);
        if (m_fileVolume)
            return QDir::toNativeSeparators(m_fileVolume->getPathByFileName(name));
        return m_previewRoot.isEmpty() ? QString()
            : QDir::toNativeSeparators(QDir(m_previewRoot).absoluteFilePath(name));
    }
    QString currentPageName() const { return m_pages.isEmpty() ? QString() : m_pages.first().path; }

    QString volumePath() const { return m_fileVolume ? m_fileVolume->volumePath() : QString(); }
    QString realVolumePath() const { return m_fileVolume ? m_fileVolume->realVolumePath() : QString(); }
    const VolumeManager *currentVolume() const { return m_fileVolume; }
    bool isArchive() const { return m_fileVolume && m_fileVolume->isArchive(); }
    bool isFolder() const { return m_fileVolume && !m_fileVolume->isArchive(); }
    int size() const { return m_fileVolume ? m_fileVolume->size() : m_comparison ? m_comparison->size() : 0; }

signals:
    void pagesCleared();
    void pageAdded(const ImageContent &page, qvEnums::ZoomOnChange zoom);
    void readyForPaint();
    void firstImageReady();
    void pageChanged();
    // A direct image can be visited before its folder is ready for navigation.
    void volumeVisited(QString path);
    void volumeChanged(QString path);
    void listingChanged();
    void comparisonChanged(bool active);
    void comparisonRefined();

public slots:
    void onSlideShowStarted();
    void onSlideShowStopped();


private:
    static constexpr int pageInterval = 10;
    static QStringList enumVolumes(const QDir &dir);
    void moveVolume(Direction direction);
    void updateRendering();
    ImageContent pageForTurn(int index);
    void rebuildSpread(bool opening = false, std::optional<Prefetch> turn = {});
    void finishTurn();
    void publishTurn();
    void commitPaintedProgress();
    QSize prefitViewport() const;
    struct Turn {
        Prefetch mode;
        bool saveProgress;
        bool painted = false;
    };
    std::optional<Turn> m_turn;
    bool m_finishQueued = false;
    QTimer m_folderDetails;
    bool m_folderDetailsDue = false;
    void appendPage(ImageContent page, qvEnums::ZoomOnChange zoom);
    void wrapFolder(Direction direction);
    void leaveVolume();
    void resetVolume();
    void announceVolume(bool alreadyVisited = false);
    void cancelImageOpen();
    void openSiblings(const VolumeLocation &location, DirectoryImage source);
    ImageOpen beginImageOpen(const VolumeLocation &location) const;
    int openingIndex(const VolumeLocation &location);
    bool activateVolume(const VolumeLocation &location, bool coverOnly = false);
    VolumeManager *addVolumeCache(const VolumeLocation &location, bool onlyCover, bool immediate);
    void stopWatching();
    void watchDirectories();
    void watchPages();
    void scheduleRefresh(int delay = 100);
    void scanFolder();
    void applyListing(VolumeManager::Listing listing);
    const ViewerProfile &m_profile;
    BookProgressManager &m_progress;
    QFileSystemWatcher m_watcher;
    QTimer m_refreshTimer;
    QFutureWatcher<VolumeManager::Listing> *m_scan = nullptr;
    QSet<QString> m_modified;
    int m_readRetries = 0;
    int m_currentPage = 0;
    Direction m_direction = Forward;
    bool m_openingSingle = false;
    bool m_randomSlideshow = false;
    QVector<ImageContent> m_pages;
    QString m_previewRoot; // Only while the displayed file has no index.
    OwnedFutureCache<VolumeManager> m_volumes;

    VolumeManager* m_fileVolume; // Borrowed from m_volumes until the next open or shutdown.
    std::unique_ptr<FolderComparison> m_comparison;
    QSize m_viewport;

    // Only commands received while the selected file has no index yet.
    bool deferNavigation(auto command, auto... args)
    {
        if (!openingImage())
            return false;
        m_afterOpen.append(std::bind_front(command, this, args...));
        return true;
    }
    QList<std::function<void()>> m_afterOpen;
    QFutureWatcher<DirectoryImage> *m_read = nullptr;
    struct FileOpen final : QFutureWatcher<std::unique_ptr<VolumeManager>> {
        using QFutureWatcher::QFutureWatcher;
        std::stop_source stop;
    };
    QSet<FileOpen *> m_fileOpens;
    FileOpen *m_latestOpen = nullptr;
};

#endif // PAGEMANAGER_H
