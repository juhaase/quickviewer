#ifndef PAGEMANAGER_H
#define PAGEMANAGER_H

#include <QtGui>
#include "volumemanager.h"
#include "volumelocation.h"
#include "pagenavigation.h"

class BookProgressManager;
struct ViewerProfile;

class PageManagerProtocol
{
public:
    virtual int size()=0;
    virtual int currentPage()=0;
    virtual QString volumePath()=0;
    virtual QString currentPagePath()=0;
};

class PageManager : public QObject, public PageManagerProtocol
{
    Q_OBJECT
public:
    PageManager(QObject *parent, const ViewerProfile &profile, BookProgressManager &progress);
    ~PageManager() override;

    // Volumes
    bool loadVolume(const QString &path, bool allowSpread = false);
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
    PageNavigation navigation();
    void firstPage();
    void lastPage();
    void nextOnlyOnePage();
    void prevOnlyOnePage();
    void reloadCurrentPage();
    void addNewPage(ImageContent ic, bool pageNext);
    void clearPages();
    QSize viewportSize() const { return m_viewport; }
    void setViewportSize(QSize size) { m_viewport = size; }
    void bookProgress();
    void sort(qvEnums::ImageSortBy sortBy);

    // Get String
    int currentPageCount() { return m_pages.size(); }
    int currentPage() override { return m_currentPage; }
    QVector<ImageContent>& currentPageContent() { return m_pages; }
    QString currentPagePath() override {
        if(!m_fileVolume || m_pages.isEmpty())
            return "";
        return QDir::toNativeSeparators(m_fileVolume->getPathByFileName(m_pages[0].Path));
    }
    QString currentPageName() const { return m_pages.isEmpty() ? QString() : m_pages.first().Path; }

    /**
     * @brief currentPageNumAsString: for the label text on PageBar
     * @return (10-11/2182)
     *      or (10/2182)
     */
    QString currentPageNumAsString() const;
    QString pageSignage(int page) const;

    QString volumePath() override { return m_fileVolume ? m_fileVolume->volumePath() : ""; }
    QString realVolumePath() { return m_fileVolume ? m_fileVolume->realVolumePath() : ""; }
    bool isArchive() {
        if(!m_fileVolume) return false;
        return m_fileVolume->isArchive();
    }
    bool isFolder() {
        if(!m_fileVolume) return false;
        return !m_fileVolume->isArchive();
    }

    int size() override { return m_fileVolume ? m_fileVolume->size() : 0; }

signals:
    /**
     * @brief pagesNolongerNeeded pages is no longer needed. page will be cleared
     */
    void pagesNolongerNeeded();

    void readyForPaint();
    /**
     * @brief pageChanged pages have been changed
     */
    void pageChanged();
    /**
     * @brief volumeChanged the volume has been changed
     */
    void volumeChanged(QString path);
    /**
     * @brief addNewPage add a new page. if it is dual view, 2 times called
     * @param pageNum
     */
    void pageAdded(ImageContent ic, bool pageNext);

public slots:
    void onSlideShowStarted();
    void onSlideShowStopped();


private:
    static constexpr int pageInterval = 10;
    static QStringList enumVolumes(const QDir &dir);
    void moveVolume(Direction direction);
    void updateRendering();
    void rebuildSpread();
    void leaveVolume();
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
    bool m_prohibit2Pages;
    QVector<ImageContent> m_pages;
    OwnedFutureCache<VolumeManager> m_volumes;

    VolumeManager* m_fileVolume; // Borrowed from m_volumes until the next open or shutdown.
    QSize m_viewport;

    using FileOpen = QFutureWatcher<VolumeManager *>;
    QSet<FileOpen *> m_fileOpens;
    FileOpen *m_latestOpen = nullptr;
};

#endif // PAGEMANAGER_H
