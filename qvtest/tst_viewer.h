#pragma once

#include <QJsonObject>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include "mainwindow.h"
#include "qvapplication.h"

namespace ViewerFixtures {
VolumeOptions volumeOptions();
QString root();
QString page(int index);
bool makeScrollingFolder(const QDir &folder);
QColor pageColor(int index);
bool writeBytes(const QString &name, const QByteArray &data);
QByteArray taggedJpeg(int orientation, bool dimensions = true);
QJsonObject processSample();
}

// Qt Test runs slots in declaration order. Preserve this order across
// source files, including fixture creation, workloads and final receipts.
class ViewerTest final : public QObject
{
    Q_OBJECT

    MainWindow *window = nullptr;
    ImageView *view = nullptr;
    int paints = 0;
    int interimFrames = 0;
    const bool functionalOnly = qEnvironmentVariableIntValue("QV_FUNCTIONAL_ONLY");
    QJsonObject measurements;
#ifdef QV_PROFILE_VIEWER
    QJsonObject stages;
    void recordStages(const QString &name);
    void profileArchiveReads(const QString &path);
    void profileSingleTurns(bool idle);
    void profileScrollingFolder();
    void profileInactiveVolume();
    void profileBook(const QDir &folder, const QString &type, const QString &start);
#endif
    QTemporaryDir liveFolders; // Keep watched folders until the viewer closes.

    Q_INVOKABLE void captureVersionUrl(QUrl url) { setProperty("versionUrl", url); }
    QAction *action(const char *id) const;
    bool eventFilter(QObject *watched, QEvent *event) override;
    QColor center() const;
    double waitForPage(int index, int before, QElapsedTimer &clock);
    void verifyFileHandoff();
    static CatalogWatcher *indexCatalog(ThumbnailManager *manager, const CatalogRecord &request);

private slots:

    // driver
    void init();
    void initTestCase();
    void fixtures();

    // decoding
    void metadataFields();
    void printResolution();
    void exifPrintResolution();
    void containerPrintResolution();
    void nativeSvg();
    void resizing();
    void resizingAlpha();
    void filterKernels();
    void filterEdges();
    void sigmoidalUpscaling();
    void packedPixelRows();
    void independentPageDecoding();
    void decoderSettingsInvalidatePixels();
    void readerFallback();
    void truncatedJpeg();
    void svgOptions();
    void bitmapAndIconFormats();

    // workloads
    void navigation();

    // interaction
    void viewActions();
#ifdef QV_WITH_LUMINOR
    void adjustmentPixels();
    void adjustmentLayout_data();
    void adjustmentLayout();
    void adjustmentControls();
#endif
    void switchDockedPanels();
#ifdef QV_WITH_LUMINOR
    void closeAdjustmentPanel();
#endif
    void exif();
    void animation();

    // workloads
    void decode();

    // catalog
    void catalogFormats();
    void catalog();

    // profiles
    void fileAssociations();
    void chineseZoomLabel();
    void missingTextCatalog();
    void missingTheme();
    void versionHelp();
    void languageMenu();
    void installedLanguages_data();
    void installedLanguages();
    void translatedTheme();
    void translatedPanels();
    void readingProgress();
    void idleSingleInstance();
    void isolatedProgress();
    void progressAtStartup();
    void incompleteProgress();
    void resumeByName();
    void saveAfterIncompleteProgress();
    void exclusiveMenuChoices();
    void isolatedProfile();
    void scalingChoices();
    void copyPathShortcuts();
    void toggleArea();
    void retiredLanczosProfile();
    void zoomShortcutProfiles();
    void shortcutEditor();
    void concurrentShortcuts();
    void recentPaths();
    void historyMenu();

    // navigation
    void openLocation_data();
    void openLocation();
    void cachedSortOrder();

    // rendering
    void lateResizeResult();
    void progressiveResize();
    void ewaPreview();
    void windowFilters();
    void decodedBeforePrefit();
    void folderRaster();
    void parallelReductions();
#ifdef QV_WITH_D3D11
    void gpuReductions();
#endif
    void viewportPans();
    void fittedImage_data();
    void fittedImage();
    void fitPageUpdates();
    void fitPageMargins();
    void fullscreenCaption();
    void pageCaptions_data();
    void pageCaptions();

    // navigation
    void spreadNavigation();
    void volumeBoundaryActions();
    void progressAfterJump();
    void controlsDuringScroll();
    void browsingOptions();
    void shuffleFolder();
    void followFolderSelection();
    void thumbnailBrowsing();
    void archiveThumbnails();
    void startupBeforeLayout();
    void staleFolderOpensImageFirst();
    void fileReplacedDuringOpen();
    void supersededOpen();

    // folder comparison
    void comparisonPixels();
    void comparisonRows();
    void comparisonLayout();
    void comparisonDialog();
    void comparisonDifferenceToggle();
    void comparisonNavigation();
    void comparisonCache();
    void comparisonLifetime();
    void comparisonLiveEdits();
    void comparisonLiveFolders();
    void comparisonLiveCache();

    // files
    void liveFolderEdits();
    void liveFolderMembership();
    void removedBeforeNotification();
    void refreshedSpread();
    void liveNestedFolder();
    void openNewFileWithoutWaiting();
    void partialAndRepeatedWrites();
    void liveSizeOrder();
    void bulkMoveAndSwitch();
    void fillEmptyFolder();
    void copyDisplayedFile();
    void fileDestinations();
    void unavailableDestination();
    void lockedAndRenamedPage();
    void deleteLastPage();
    void folderPaneChanges();
    void archiveNavigation_data();
    void archiveNavigation();
    void rarAndCompressedBooks();
    void archiveCatalog();

    // decoding
    void mismatchedExtension_data();
    void mismatchedExtension();
    void cameraFields();
    void cameraOrientation_data();
    void cameraOrientation();
    void exifWithoutDimensions();
    void jpegMetadataAfterOtherAppData();

    // interaction
    void shortcutGroups();
    void scrollingShortcuts();
    void firstViewerKey_data();
    void firstViewerKey();
    void cursorPanning_data();
    void cursorPanning();
    void fullscreenViewportChange();
    void viewerFocusControls();
    void exifShortcut();

    // catalog
    void catalogTitle();
    void catalogScan();
    void catalogBatchSnapshots();
    void catalogHierarchy();
    void missingCatalogRoot();
    void catalogSerialRollback();
    void catalogOrderFailure();
    void catalogShutdown();
    void catalogDrop();
    void pendingCatalogEdit();
    void catalogRetry();
    void catalogControls_data();
    void catalogControls();
    void catalogNavigation();

    // navigation
    void readerLifetime();
    void prefetchedBookOwnership();
    void prefetchOrder();
    void folderReadAhead();
    void rollingFolderCache();
    void imageCacheOrder();
    void cancelQueuedPages();
    void resumeSpread();
    void cacheReplacement();
    void cacheEviction();
    void recursiveSwitch();

    // workloads
    void linkedFolders();
    void memoryDiagnostics();
#ifdef Q_OS_WIN

    // profiles
    void programFilesLocation();
#endif
    void restartSession();
    void relaunch_data();
    void relaunch();

    // rendering
    void largePage_data();
    void largePage();
    void resizeAspect();
    void viewportDimensions();
    void pagePlacement();
    void printPlacement();
    void splitPagePixels();
    void smallerPageRepaintsMargins();
    void zoomControls_data();
    void zoomControls();

    // formats
    void fileDialogFormats();
    void catalogFileSuffixes();
    void fileAssociationFormats();
    void selectAssociations();
    void fileMetadataSize_data();
    void fileMetadataSize();

    // rendering
    void spreadPageLifetime();

    // interaction
    void finiteAnimation();
    void sliderStyleLifetime();
    void optionsLifetime();
    void slideshowLifetime();
    void changeSlideshowOrder();
    void touchNavigation_data();
    void touchNavigation();
    void touchPinch();
    void closeWithDetachedPanel();

    // driver
#ifdef QV_PROFILE_VIEWER
    void cleanup();
    void profileSources();
    void profileDisplay();
    void profileComparison();
    void profileScaling();
    void profileViewport();
#endif
    void cleanupTestCase();
};
