#include "imageformats.h"
#include "imagestring.h"
#include <QtWidgets>


#include "mainwindow.h"
#include "viewertrace.h"
#include "imageview.h"
#include "ui_mainwindow.h"
#include "fileloaderdirectory.h"
#include "qv_init.h"
#include "qvapplication.h"
#include "shortcuts/keyconfigdialog.h"
#include "shortcuts/mouseconfigdialog.h"
#include "optionsdialog.h"
#include "catalogwindow.h"
#include "folderwindow.h"
#include "renamedialog.h"
#include "exifdialog.h"
#include "exif.h"
#include "fileloader.h"
#include "qinnerframe.h"
#include "brightnesswindow.h"
#include "thumbnailbrowser.h"
#include "destinationactions.h"
#include "comparisondialog.h"
#include <utility>

#ifdef Q_OS_WIN
#include "fileassocdialog.h"
#endif

MainWindow::MainWindow(QVApplication &app, QWidget *parent)
    : QMainWindow(parent)
    , ui(std::make_unique<Ui::MainWindow>())
    , m_profile(app.profile())
    , m_shortcuts(app.getFilePathOfApplicationSetting(APP_INI))
    , m_input(*ui, m_shortcuts)
    , m_viewerWindowStateMaximized(false)
    , m_onWindowClosing(false)
    , m_pageManager(this, m_profile, *app.bookshelfManager())
    , m_catalog(this, app.catalogDatabasePath())
    , m_folderWindow(nullptr)
    , m_catalogWindow(nullptr)
    , m_brightnessWindow(nullptr)
    , m_exifDialog(nullptr)
{
    QV_TRACE(MainWindow);
    const auto arguments = app.arguments();
    const bool requested = arguments.size() > 1;
    const auto path = requested ? arguments.last() : (m_profile.files.reopenLast ? m_profile.files.lastPath : QString());
    // Restoring a spread requires its index. A single saved image can
    // start decoding before the window is laid out, like a direct open.
    auto startup = requested || !m_profile.view.dual
            ? m_pageManager.prepareStartupImage(path) : std::nullopt;
    {
        QV_TRACE(SetupUi);
        ui->setupUi(this);
    }
    m_menubarFontSize = ui->menuBar->font().pointSize();
	m_pageSliderHeight = ui->pageSlider->height();

#ifndef Q_OS_WIN
    ui->actionRegistAssocsUAC->setVisible(false);
    ui->actionRegistAssocs->setVisible(false);
#endif

#ifdef Q_OS_MACOS
    ui->menuBar->setNativeMenuBar(true);
    ui->actionOpenOptionsDialog->setMenuRole(QAction::PreferencesRole);
    ui->actionAppVersion->setMenuRole(QAction::AboutRole);
    ui->actionExit->setMenuRole(QAction::QuitRole);
    ui->actionOpenKeyConfig->setMenuRole(QAction::NoRole);
    ui->actionOpenMouseConfig->setMenuRole(QAction::NoRole);
    ui->actionCheckVersion->setMenuRole(QAction::ApplicationSpecificRole);
#endif

    // A first file opened in an empty window needs the same viewport
    // before and after indexing. Resolve only the missing layout first.
    connect(&m_pageManager, &PageManager::firstImageReady, this, [this] {
        if (ui->pageFrame->isHidden() && m_profile.window.showPageBar && !isFullScreen()) {
            ui->pageFrame->show();
            ui->verticalLayout->activate();
        }
    });
    ui->graphicsView->setPageManager(&m_pageManager);
    setAcceptDrops(true);

    m_shortcuts.bind(*ui);
    connect(ui->actionCompareFolders, &QAction::triggered, this, &MainWindow::compareFolders);
    connect(ui->actionComparisonDifference, &QAction::triggered, this, [this](bool show) {
        if (m_pageManager.comparing()) {
            m_profile.comparison.difference = show;
            m_pageManager.setComparisonDifference(show);
        }
    });
    connect(&m_pageManager, &PageManager::comparisonChanged, this, &MainWindow::setComparisonMode);
    if (!m_profile.files.destinations.isEmpty())
        destinations();
    connect(ui->actionConfigureDestinations, &QAction::triggered, this, [this] {
        destinations().configure();
        resetShortcutKeys();
    });
    resetShortcutKeys();

    // Context menus(independent from menuBar)
    ui->menuBar->removeAction(ui->menuContextMenu->menuAction());
    m_contextMenu = ui->menuContextMenu;

    // setup checkable menus
    ui->actionFitting->setChecked(m_profile.view.fitting);
    ui->graphicsView->on_fitting_triggered(m_profile.view.fitting);
    auto bindChoices = [this](auto current, std::initializer_list<std::pair<QAction *, decltype(current)>> choices,
                              auto apply) {
        auto *group = new QActionGroup(this);
        for (const auto &choice : choices) {
            auto *action = choice.first;
            group->addAction(action);
            action->setChecked(choice.second == current);
            connect(action, &QAction::triggered, this, [apply, value = choice.second] { apply(value); });
        }
    };
    bindChoices(m_profile.files.order, {
        {ui->actionSortByFileName, qvEnums::SortByFileName},
        {ui->actionSortByFileNameDescending, qvEnums::SortByFileNameDescending},
        {ui->actionSortByFileSize, qvEnums::SortByFileSize},
        {ui->actionSortByFileSizeDescending, qvEnums::SortByFileSizeDescending},
        {ui->actionSortByModifiedTime, qvEnums::SortByModifiedTime},
        {ui->actionSortByModifiedTimeDescending, qvEnums::SortByModifiedTimeDescending},
    }, [this](qvEnums::ImageSortBy order) {
        ui->actionShuffleFolder->setChecked(false);
        if (m_profile.files.order != order) {
            m_profile.files.order = order;
            m_pageManager.sort(order);
        }
    });
    bindChoices(m_profile.view.zoomOnChange, {
        {ui->actionKeepZoom, qvEnums::KeepZoom},
        {ui->actionRestoreFit, qvEnums::RestoreFit},
        {ui->actionActualPixels, qvEnums::ActualPixels},
    }, [this](qvEnums::ZoomOnChange mode) { m_profile.view.zoomOnChange = mode; });
    ui->actionShuffleFolder->setChecked(m_profile.view.shuffleFolder);
    connect(ui->actionShuffleFolder, &QAction::toggled, this, [this](bool enabled) {
        m_profile.view.shuffleFolder = enabled;
        m_pageManager.updateFolderShuffle();
    });
    ui->actionLoopFolder->setChecked(m_profile.view.loopFolder);
    connect(ui->actionLoopFolder, &QAction::toggled, this, [this](bool enabled) {
        m_profile.view.loopFolder = enabled;
    });
    ui->actionHideWindowScrollBars->setChecked(m_profile.window.hideWindowScrollBars);
    connect(ui->actionHideWindowScrollBars, &QAction::toggled, this, [this](bool enabled) {
        m_profile.window.hideWindowScrollBars = enabled;
        ui->graphicsView->readyForPaint();
    });
    ui->actionHideFolderFullscreen->setChecked(m_profile.window.hideFolderFullscreen);
    connect(ui->actionHideFolderFullscreen, &QAction::toggled, this, [this](bool enabled) {
        m_profile.window.hideFolderFullscreen = enabled;
        updateFolderVisibility(isFullScreen());
    });
    ui->menuShader->setToolTipsVisible(true);
    ui->menu_Shader->setToolTipsVisible(true);
    bindChoices(m_profile.view.fitMode, {
        {ui->actionFitToWindow, qvEnums::FitToRect},
        {ui->actionFitToWidth, qvEnums::FitToWidth},
        {ui->actionFitToHeight, qvEnums::FitToHeight},
        {ui->actionFitToRealSize, qvEnums::FitToRealSize},
    }, [this](qvEnums::FitMode mode) {
        m_profile.view.fitMode = mode;
        ui->graphicsView->on_fitting_triggered(true);
    });
    const auto bindZoom = [view = ui->graphicsView](QAction *action, int factor) {
        connect(action, &QAction::triggered, view, [view, factor] { view->setManualZoom(factor); });
    };
    bindZoom(ui->actionZoom100, 1);
    bindZoom(ui->actionZoom200, 2);
    bindZoom(ui->actionZoom300, 3);
    bindZoom(ui->actionZoom400, 4);

    ui->actionDualView->setChecked(m_profile.view.dual);
    ui->graphicsView->on_dualView_triggered(m_profile.view.dual);

    ui->actionStayOnTop->setChecked(m_profile.window.stayOnTop);
    setWindowFlag(Qt::WindowStaysOnTopHint, m_profile.window.stayOnTop);

    m_fullscreenButton = new QToolButton(this);
    m_fullscreenButton->setToolTip(tr("&Fullscreen"));
    m_fullscreenButton->setCheckable(true);
    m_fullscreenButton->setIcon(QIcon(":/icons/fullscreen"));
    connect(m_fullscreenButton, SIGNAL(clicked(bool)), this, SLOT(onActionFullscreen_triggered()));
    connect(ui->actionFullscreen, SIGNAL(toggled(bool)), m_fullscreenButton, SLOT(setChecked(bool)));
    ui->menuBar->setCornerWidget(m_fullscreenButton);

    ui->actionLargeToolbarIcons->setChecked(m_profile.window.largeToolbarIcons);
    ui->actionLargeToolbarIcons->triggered(m_profile.window.largeToolbarIcons);

    ui->graphicsView->on_rightSideBook_triggered(m_profile.view.rightToLeft);
    ui->actionRightSideBook->setChecked(m_profile.view.rightToLeft);
    ui->actionLoupeTool->setChecked(m_profile.view.loupe);
    ui->actionScrollWithCursorWhenZooming->setChecked(m_profile.view.scrollWithCursor);

    ui->actionWideImageAsOneView->setChecked(m_profile.view.wideAlone);
    ui->actionFirstImageAsOneView->setChecked(m_profile.view.coverAlone);
    ui->actionSeparatePagesWhenWideImage->setChecked(m_profile.view.splitWide);

    ui->actionShowSubfolders->setChecked(m_profile.files.recursive);

    ui->actionAutoLoaded->setChecked(m_profile.files.reopenLast);
    ui->actionSavingHistory->setChecked(m_profile.files.disableHistory);

    ui->actionDontEnlargeSmallImagesOnFitting->setChecked(m_profile.view.dontEnlargeSmall);
    ui->actionRestoreWindowState->setChecked(m_profile.window.restore);
    ui->actionBeginAsFullscreen->setChecked(m_profile.window.startFullscreen);
    ui->actionShowFullscreenSignage->setChecked(m_profile.window.fullscreenSignage);
    ui->actionShowPanelSeparateWindow->setChecked(m_profile.window.separatePanels);
    ui->actionHideMouseCursorInFullscreen->setChecked(m_profile.window.hideMouseCursorInFullscreen);

    // Languages
    qApp->languageSelector()->initializeMenu(ui->menuChange_Language);
    // The selector creates this option dynamically, outside retranslateUi().
    const auto textPreference = [] {
        return QLanguageSelector::tr("Always use text translation",
                                     "Menu text that uses textual translation rather than regular qm format");
    };
    for (auto *item : ui->menuChange_Language->actions()) {
        if (item->text() == textPreference())
            connect(qApp->languageSelector(), &QLanguageSelector::languageChanged, item,
                    [item, textPreference] { item->setText(textPreference()); });
    }
    connect(qApp->languageSelector(), SIGNAL(languageChanged(QString)), this, SLOT(onLanguageSelector_languageChanged(QString)));
    connect(qApp->languageSelector(), SIGNAL(openTextEditorForLanguage(LanguageInfo)), this, SLOT(onLanguageSelector_openTextEditorForLanguage(LanguageInfo)));

    // ToolBar/PageBar/StatusBar/MenuBar
    ui->actionShowToolBar->setChecked(m_profile.window.showToolBar);
    ui->actionShowToolBar->triggered(m_profile.window.showToolBar);
    ui->actionShowPageBar->setChecked(m_profile.window.showPageBar);
    ui->actionShowPageBar->triggered(m_profile.window.showPageBar);
    ui->actionShowStatusBar->setChecked(m_profile.window.showStatusBar);
    ui->actionShowStatusBar->triggered(m_profile.window.showStatusBar);
    ui->actionShowMenuBar->setChecked(m_profile.window.showMenuBar);
    if(!m_profile.window.showMenuBar)
        menuBar()->hide();
    // Lay out a direct launch at its final size, before the first fit.
    if (!startup)
        ui->pageFrame->hide();
    else
        ui->pageSlider->setEnabled(false);

    // Build these lists from the current profile only when requested.
    connect(ui->menuHistory, &QMenu::aboutToShow, this, &MainWindow::makeHistoryMenu);
    connect(ui->menuHistory, &QMenu::triggered, this, &MainWindow::onMenuHistory_triggered);
    ui->actionLoadBookmark->setMenu(ui->menuLoadBookmark);
    connect(ui->menuLoadBookmark, &QMenu::aboutToShow, this, &MainWindow::makeBookmarkMenu);
    connect(ui->menuLoadBookmark, &QMenu::triggered, this, &MainWindow::onMenuLoadBookmark_triggered);

    // Folders
    ui->actionOpenVolumeWithProgress->setChecked(m_profile.files.resumeReading);
    ui->actionShowReadProgress->setChecked(m_profile.folder.showProgress);
    ui->actionSaveReadProgress->setChecked(m_profile.files.saveProgress);
    ui->actionSaveFolderViewWidth->setChecked(m_profile.folder.saveWidth);

    // Catalogs
    ui->actionCatalogIconLongText->setChecked(m_profile.catalog.iconLongText);
    ui->actionSearchTitleWithOptions->setChecked(m_profile.catalog.searchTitleWithOptions);
    ui->actionCatalogTitleWithoutOptions->setChecked(m_profile.catalog.titleWithoutOptions);
    ui->actionShowTagBar->setChecked(m_profile.catalog.showTagBar);
    ui->actionSaveCatalogViewWidth->setChecked(m_profile.catalog.saveWidth);

    bindChoices(m_profile.catalog.viewMode, {
        {ui->actionCatalogViewList, qvEnums::List},
        {ui->actionCatalogViewIcon, qvEnums::Icon},
        {ui->actionCatalogViewIconNoText, qvEnums::IconNoText},
    }, [this](qvEnums::CatalogViewMode mode) {
        m_profile.catalog.viewMode = mode;
        if (m_catalogWindow)
            m_catalogWindow->resetViewMode();
    });

    ui->statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    ui->statusBar->addPermanentWidget(ui->statusLabel, 1);
    ui->statusLabel->installEventFilter(this);
    setPageCaption(tr("Any folder or archive is not loaded.", "The text of the status bar to be displayed when there is no image to be displayed immediately after the application is activated"));

    // Scaling
    ui->actionShaderBilinearBeforeCpuBicubic->setVisible(false);
#ifdef QV_WITHOUT_OPENGL
    ui->actionShaderBicubic->setVisible(false);
    ui->actionShaderLanczos->setVisible(false);
#endif
    ui->actionBackgroundScaling->setChecked(m_profile.shader.backgroundScaling);
    connect(ui->actionBackgroundScaling, &QAction::toggled, this, [this](bool enabled) {
        m_profile.shader.backgroundScaling = enabled;
        ui->graphicsView->readyForPaint();
    });
    ui->actionSigmoidalUpscaling->setChecked(m_profile.shader.sigmoid);
    connect(ui->actionSigmoidalUpscaling, &QAction::toggled, this, [this](bool enabled) {
        m_profile.shader.sigmoid = enabled;
        ui->graphicsView->readyForPaint();
    });
    const std::initializer_list<std::pair<QAction *, qvEnums::ShaderEffect>> filters{
        {ui->actionShaderNearestNeighbor, qvEnums::NearestNeighbor},
        {ui->actionShaderBilinear, qvEnums::Bilinear},
#ifndef QV_WITHOUT_OPENGL
        {ui->actionShaderBicubic, qvEnums::Bicubic},
        {ui->actionShaderLanczos, qvEnums::Lanczos},
#endif
        {ui->actionShaderBilinearBeforeCpuBicubic, qvEnums::BilinearAndCpuBicubic},
        {ui->actionShaderCpuBicubic, qvEnums::CpuBicubic},
        {ui->actionShaderCpuSpline16, qvEnums::CpuSpline16},
        {ui->actionShaderCpuSpline36, qvEnums::CpuSpline36},
        {ui->actionShaderCpuLanczos3, qvEnums::CpuLanczos3},
        {ui->actionShaderCpuMks2021, qvEnums::CpuMks2021},
        {ui->actionShaderCpuEwaLanczosSharp, qvEnums::CpuEwaLanczosSharp},
        {ui->actionShaderCpuEwaRobidouxSharp, qvEnums::CpuEwaRobidouxSharp},
        {ui->actionShaderCpuEwaMitchell, qvEnums::CpuEwaMitchell},
        {ui->actionShaderCpuArea, qvEnums::CpuArea},
    };
    bindChoices(m_profile.shader.effect, filters, [this](qvEnums::ShaderEffect effect) {
        auto &shader = m_profile.shader;
        if (effect == qvEnums::CpuArea && shader.effect != qvEnums::CpuArea)
            shader.beforeArea = shader.effect;
        shader.effect = effect;
        ui->graphicsView->readyForPaint();
    });
    connect(ui->actionToggleArea, &QAction::triggered, this, [this, choices = QList(filters)] {
        const auto &shader = m_profile.shader;
        if (shader.effect != qvEnums::CpuArea) {
            ui->actionShaderCpuArea->trigger();
            return;
        }
        // Route both directions through the regular selection and repaint.
        for (const auto &[action, effect] : choices) {
            if (effect == shader.beforeArea && effect != qvEnums::CpuArea) {
                action->trigger();
                return;
            }
        }
        ui->actionShaderBilinear->trigger();
    });
#ifndef QV_WITH_LUMINOR
    ui->actionShowRetouchWindow->setVisible(false);
#endif
    m_input.attach();
    ui->mainToolBar->installEventFilter(this);
    ui->pageFrame->installEventFilter(this);

    connect(&m_pageManager, SIGNAL(pageChanged()), this, SLOT(onPageManager_pageChanged()));
    connect(&m_pageManager, &PageManager::volumeVisited, this, [this](const QString &path) {
        if (!m_profile.files.disableHistory)
            m_profile.history.remember(path);
        if (!m_pageManager.size()) {
            // The requested image has been painted but the count and
            // position are unknown until the folder worker finishes.
            ui->pageLabel->clear();
            ui->actionThumbnailGrid->setEnabled(false);
            ui->pageSlider->setEnabled(false);
            setPageCaption(m_pageManager.currentPageName());
            setWindowTitle(m_pageCaption + " - " + QCoreApplication::applicationName());
        }
    });
    connect(&m_pageManager, &PageManager::volumeChanged, this, &MainWindow::onPageManager_volumeChanged);
    ui->actionThumbnailGrid->setEnabled(false);
    connect(ui->actionThumbnailGrid, &QAction::triggered, this, [this] {
        thumbnails().showGrid(ui->actionThumbnailGrid->text());
    });
    connect(ui->pageSlider, &PageSlider::previewRequested, this, [this](int row, QPoint anchor) {
        if (m_pageManager.currentVolume() && m_pageManager.size())
            thumbnails().preview(row, anchor);
    });
    connect(ui->pageSlider, &PageSlider::previewHidden, this, [this] {
        if (m_thumbnails)
            m_thumbnails->dismissPreview();
    });
    connect(ui->graphicsView, SIGNAL(scrollModeChanged(bool)), this, SLOT(onScrollModeChanged(bool)));
    connect(ui->graphicsView, SIGNAL(zoomingChanged()), this, SLOT(onPageManager_pageChanged()));
    connect(ui->graphicsView, &ImageView::fittingChanged, ui->actionFitting, &QAction::setChecked);
    connect(ui->graphicsView, SIGNAL(slideShowStopped()), this, SLOT(onSlideShowStopped()));

    setWindowTitle(QString("%1 v%2").arg(qApp->applicationName()).arg(qApp->applicationVersion()));
    // WindowState Restoreing
    if(m_profile.window.startFullscreen) {
        if(m_profile.window.hideMouseCursorInFullscreen)
            ui->graphicsView->setCursor(Qt::BlankCursor);
        showFullScreen();
    } else if(m_profile.window.restore) {
        restoreGeometry(m_profile.window.geometry);
        restoreState(m_profile.window.state);
    }
    if(isFullScreen()) {
        menuBar()->hide();
        ui->mainToolBar->hide();
        ui->pageFrame->hide();
        statusBar()->hide();
        ui->actionFullscreen->setChecked(true);
        ui->graphicsView->setWillFullscreen(true);
        ui->graphicsView->readyForPaint();
    }

    if (startup)
        m_pageManager.watchImageOpen(std::move(*startup));
    else if (!path.isEmpty())
        loadVolume(path, !requested);
    if (requested)
        setWindowTop(!m_profile.window.raiseOnOpen);
}


MainWindow::~MainWindow()
{
    if(m_profile.files.reopenLast && !m_pageManager.comparing() && m_pageManager.currentPageCount() > 0) {
        QString path = QDir::fromNativeSeparators(m_pageManager.currentPagePath());
        m_profile.files.lastPath = path;
    }
    qApp->saveSettings();
}

void MainWindow::resetShortcutKeys()
{
    m_shortcuts.apply(ui->graphicsView->isScrollMode());
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if(e->mimeData()->hasFormat("text/uri-list"))
    {
        e->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent *e)
{
    if(e->mimeData()->hasUrls()) {
        QList<QUrl> urlList = e->mimeData()->urls();
        for (int i = 0; i < 1; i++) {
            QUrl url = urlList[i];
            loadVolume(QDir::toNativeSeparators(url.toLocalFile()));
            if(m_profile.window.raiseOnDrop)
                setWindowTop(false);
        }
    }
}

void MainWindow::wheelEvent(QWheelEvent *event)
{
    if (!m_input.wheel(*event))
        QMainWindow::wheelEvent(event);
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    // On reactivation Qt can deliver the first key to the window itself.
    // Also let the page bar and toolbar pass through keys they did not use.
    auto *focus = focusWidget();
    if ((!focus || focus == this || focus == ui->graphicsView->viewport()
         || focus == ui->pageSlider || focus == m_fullscreenButton || ui->mainToolBar->isAncestorOf(focus))
        && m_input.keyPress(*event)) {
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    m_onWindowClosing = true;
    m_profile.window.geometry = saveGeometry();
    m_profile.window.state = saveState();
    onFolderWindow_closed();
    onCatalogWindow_closed();
    onBrightnessWindow_closed();
    onExifDialog_closed();
    QMainWindow::closeEvent(event);
}

bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == ui->statusLabel) {
        if (event->type() == QEvent::Resize || event->type() == QEvent::FontChange)
            setPageCaption(m_pageCaption);
        return false;
    }
    if (event->type() == QEvent::ShortcutOverride)
        return true;
    if (event->type() == QEvent::ContextMenu && obj == ui->mainToolBar)
        return true;
    if (event->type() == QEvent::Leave && isFullScreen()
            && (obj == ui->mainToolBar || obj == ui->pageFrame)) {
        static_cast<QWidget *>(obj)->hide();
        return true;
    }
    return QMainWindow::eventFilter(obj, event);
}

void MainWindow::loadVolume(const QString &path, bool allowSpread)
{
    QV_TRACE(OpenRequest);
    if (m_pageManager.loadVolume(path, allowSpread)) {
        if (!m_pageManager.openingImage())
            changeFolderPath(m_pageManager.volumePath());
        return;
    }

    if(changeFolderPath(path))
        return;

    createFolderWindow(true, path);
    setPageCaption(tr("Image file not found.", "Text to display in the status bar when failed to open the specified Volume"));
}


static QString pathMenuText(qsizetype index, QString label)
{
    static constexpr QLatin1StringView shortcuts("1234567890ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    label.replace('&', "&&");
    if (index >= shortcuts.size())
        return label;
    return QString("&%1: %2").arg(shortcuts.at(index)).arg(label);
}

void MainWindow::makeHistoryMenu()
{
    ui->menuHistory->clear();
    const auto &history = m_profile.history.items;
    for (qsizetype i = 0; i < history.size(); ++i) {
        const auto &path = history.at(i);
        ui->menuHistory->addAction(pathMenuText(i, path))->setData(path);
    }
}

void MainWindow::makeBookmarkMenu()
{
    ui->menuLoadBookmark->clear();
    const auto &bookmarks = m_profile.bookmarks.items;
    if (bookmarks.isEmpty())
        return;
    for (qsizetype i = 0; i < bookmarks.size(); ++i) {
        const auto &path = bookmarks.at(i);
        const QFileInfo info(path);
        const auto label = info.fileName() + " - " + info.dir().dirName();
        ui->menuLoadBookmark->addAction(pathMenuText(i, label))->setData(path);
    }
    ui->menuLoadBookmark->addSeparator();
    ui->menuLoadBookmark->addAction(ui->actionClearBookmarks);
}

void MainWindow::showStartupPanel()
{
    switch(m_profile.window.startupPanel) {
    case qvEnums::NoViewStartup: break;
    case qvEnums::FolderStartup:
        createFolderWindow(!m_profile.window.separatePanels);
        updateFolderVisibility(isFullScreen());
        break;
    case qvEnums::CatalogStartup: createCatalogWindow(!m_profile.window.separatePanels); break;
    case qvEnums::RetouchStartup: createBrightnessWindow(!m_profile.window.separatePanels); break;
    }
}

void MainWindow::onActionExit_triggered()
{
    close();
//    QApplication::quit();
//    QCoreApplication::quit();
}

void MainWindow::onSavingHistory_triggered(bool enable)
{
    m_profile.files.disableHistory = enable;
}

void MainWindow::onActionClearHistory_triggered()
{
    m_profile.history.items.clear();
}

void MainWindow::onGraphicsView_anchorHovered(Qt::AnchorPoint anchor)
{
    bool fullscreen = isFullScreen();
    bool showMenubar = fullscreen ? !m_profile.window.hideMenuBarInFullscreen : (!m_profile.window.showMenuBar   && !m_profile.window.hideMenuBarPermanently);
    bool showToolbar = fullscreen ? !m_profile.window.hideToolBarInFullscreen : (!m_profile.window.showToolBar   && !m_profile.window.hideToolBarPermanently);
    bool showPageBar = fullscreen ? !m_profile.window.hidePageBarInFullscreen : (!m_profile.window.showPageBar && !m_profile.window.hidePageBarPermanently);
    if(!showToolbar && !showMenubar && !showPageBar)
        return;
    if(anchor == Qt::AnchorTop && (showMenubar || showToolbar)) {
        QInnerFrame *innerFrame = new QInnerFrame(ui->graphicsView);
        connect(innerFrame, &QInnerFrame::init, this, [this, innerFrame, showMenubar, showToolbar] {
            if(showMenubar) {
                innerFrame->layout()->addWidget(ui->menuBar);
                ui->menuBar->setVisible(true);
            }
            if(showToolbar) {
                innerFrame->layout()->addWidget(ui->mainToolBar);
                ui->mainToolBar->setVisible(true);
            }
            ui->menuBar->setCursor(Qt::ArrowCursor);
            ui->mainToolBar->setCursor(Qt::ArrowCursor);
        });
        connect(innerFrame, &QInnerFrame::deinit, this, [this, showToolbar, showMenubar] {
            bool fullscreen2 = isFullScreen();
            if(showToolbar || fullscreen2) {
                ui->mainToolBar->setVisible(false);
                addToolBar(ui->mainToolBar);
                if(!fullscreen2 && m_profile.window.showToolBar)
                    ui->mainToolBar->setVisible(true);
            }
            if(showMenubar || fullscreen2) {
                ui->menuBar->setVisible(false);
                setMenuBar(ui->menuBar);
                if(!fullscreen2 && m_profile.window.showMenuBar)
                    ui->menuBar->setVisible(true);
            }
        });
        connect(this, SIGNAL(changingFullscreen(bool)), innerFrame, SLOT(close()));
        connect(innerFrame, &QInnerFrame::closed, this, [innerFrame] {
            delete innerFrame;
        });
        innerFrame->showWithoutTitleBar();
    }
    if(anchor == Qt::AnchorBottom && !m_profile.window.hidePageBarPermanently && (showPageBar || fullscreen)) {
        QInnerFrame *innerFrame = new QInnerFrame(ui->graphicsView, Qt::AnchorBottom, m_profile.window.largeToolbarIcons ? 60 : 30);
        connect(innerFrame, &QInnerFrame::init, this, [this, innerFrame] {
            innerFrame->layout()->addWidget(ui->pageFrame);
            ui->pageFrame->show();
            ui->pageFrame->setCursor(Qt::ArrowCursor);
        });
        connect(innerFrame, &QInnerFrame::deinit, this, [this] {
            ui->pageFrame->hide();
            ui->verticalViewPage->layout()->addWidget(ui->pageFrame);
        });
        connect(this, SIGNAL(changingFullscreen(bool)), innerFrame, SLOT(close()));
        connect(innerFrame, &QInnerFrame::closed, this, [innerFrame] {
            delete innerFrame;
        });
        innerFrame->showWithoutTitleBar();
    }
    if(anchor == Qt::AnchorHorizontalCenter) {
//        ui->pageFrame->hide();
    }
    ui->graphicsView->readyForPaint();
}

void MainWindow::onScrollModeChanged(bool scrolling)
{
    m_shortcuts.apply(scrolling);
}

void MainWindow::placePanel(QWidget *panel, bool docked, int width)
{
    if (docked) {
        auto *splitter = ui->catalogSplitter;
        splitter->insertWidget(0, panel);
        splitter->setStretchFactor(0, 0);
        splitter->setStretchFactor(1, 1);
        splitter->setSizes({width, qMax(1, splitter->width() - width - splitter->handleWidth())});
    } else {
        panel->setWindowFlag(Qt::Window);
        panel->setGeometry(geometry().translated(-100, 100));
    }
    panel->show();
}

void MainWindow::retirePanel(QWidget *panel, QAction *action, qvEnums::OptionViewOnStartup choice)
{
    if (!panel)
        return;

    // closed() may run inside QWidget::closeEvent. Free the splitter slot
    // immediately but leave the widget alive until Qt finishes the event.
    panel->hide();
    if (panel->parentWidget() == ui->catalogSplitter)
        panel->setParent(this);
    panel->deleteLater();
    action->setChecked(false);
    if (!m_onWindowClosing && choice != qvEnums::NoViewStartup && choice == m_profile.window.startupPanel) {
        m_profile.window.startupPanel = m_folderWindow ? qvEnums::FolderStartup :
                                       m_catalogWindow ? qvEnums::CatalogStartup :
                                       m_brightnessWindow ? qvEnums::RetouchStartup : qvEnums::NoViewStartup;
    }
}

void MainWindow::closeAllDockedWindow()
{
    if (m_catalogWindow && !m_catalogWindow->isWindow())
        onCatalogWindow_closed();
    if (m_folderWindow && !m_folderWindow->isWindow())
        onFolderWindow_closed();
    if (m_brightnessWindow && !m_brightnessWindow->isWindow())
        onBrightnessWindow_closed();
    onExifDialog_closed();
}

////////////////////////////
//// FolderWindow
////////////////////////////
void MainWindow::followDisplayedImage()
{
    if (m_folderWindow && m_folderWindow->isVisible() && m_pageManager.isFolder())
        m_folderWindow->selectFile(m_pageManager.currentPagePath());
}

void MainWindow::updateFolderVisibility(bool fullscreen)
{
    if (!m_folderWindow)
        return;
    const bool show = !fullscreen || !m_profile.window.hideFolderFullscreen;
    m_folderWindow->setVisible(show);
    ui->actionShowFolder->setChecked(show);
    if (show)
        followDisplayedImage();
}

void MainWindow::onActionShowFolder_triggered()
{
    if (m_folderWindow && m_folderWindow->isHidden()) {
        updateFolderVisibility(false);
        return;
    }
    if(m_folderWindow) {
        onFolderWindow_closed();
        return;
    }
    createFolderWindow(!m_profile.window.separatePanels);
}

void MainWindow::onFolderWindow_closed()
{
    if (m_folderWindow)
        disconnect(&m_pageManager, nullptr, m_folderWindow, nullptr);
    retirePanel(std::exchange(m_folderWindow, nullptr), ui->actionShowFolder, qvEnums::FolderStartup);
}

void MainWindow::onFolderWindow_openVolume(QString path)
{
    loadVolume(path);
}

void MainWindow::createFolderWindow(bool docked, QString path)
{
    QString oldpath = path;
    if(m_folderWindow) {
        oldpath = m_folderWindow->currentPath();
        onFolderWindow_closed();
    }
    if(oldpath.isEmpty()) {
        oldpath = m_pageManager.volumePath();
        if(oldpath.isEmpty())
            oldpath = m_profile.folder.home;
    }
    if (docked)
        closeAllDockedWindow();
    m_folderWindow = new FolderWindow(this);
    if (!m_pageManager.openingImage() || !path.isEmpty())
        m_folderWindow->setFolderPath(oldpath, false);
    connect(m_folderWindow, &FolderWindow::closed, this, &MainWindow::onFolderWindow_closed);
    connect(m_folderWindow, &FolderWindow::openVolume, this, &MainWindow::onFolderWindow_openVolume);
    connect(&m_pageManager, &PageManager::volumeChanged, m_folderWindow, &FolderWindow::onPageManager_volumeChanged);
    // PageManager coalesces this notification after presentation.
    connect(&m_pageManager, &PageManager::pageChanged, m_folderWindow, [this] { followDisplayedImage(); });
    placePanel(m_folderWindow, docked, m_profile.folder.saveWidth ? m_profile.folder.width : 200);
    if (docked)
        m_folderWindow->setAsInnerWidget();
    else
        m_folderWindow->setAsToplevelWindow();
    m_profile.window.startupPanel = qvEnums::FolderStartup;
    ui->actionShowFolder->setChecked(true);
    followDisplayedImage();
}

bool MainWindow::changeFolderPath(QString path)
{
    if(!m_folderWindow)
        return false;
    if (m_folderWindow->currentPath() != QDir::fromNativeSeparators(path))
        m_folderWindow->setFolderPath(path, false);
    return true;
}

////////////////////////////
//// CatalogWindow
////////////////////////////
void MainWindow::onActionShowCatalog_triggered()
{
    if(m_catalogWindow) {
        onCatalogWindow_closed();
        return;
    }
    createCatalogWindow(!m_profile.window.separatePanels);
}

void MainWindow::onCatalogWindow_closed()
{
    retirePanel(std::exchange(m_catalogWindow, nullptr), ui->actionShowCatalog, qvEnums::CatalogStartup);
}

bool MainWindow::isCatalogSearching()
{
    return m_catalogWindow && !m_catalogWindow->isWindow() && m_catalogWindow->isCatalogSearching();
}

void MainWindow::createCatalogWindow(bool docked)
{
    onCatalogWindow_closed();
    if (docked)
        closeAllDockedWindow();
    m_catalogWindow = new CatalogWindow(this, *ui, m_catalog, m_profile.catalog);
    connect(m_catalogWindow, &CatalogWindow::closed, this, &MainWindow::onCatalogWindow_closed);
    connect(m_catalogWindow, &CatalogWindow::openVolume, this, &MainWindow::onCatalogWindow_openVolume);
    placePanel(m_catalogWindow, docked, m_profile.catalog.saveWidth ? m_profile.catalog.width : 200);
    if (docked)
        m_catalogWindow->setAsInnerWidget();
    else
        m_catalogWindow->setAsToplevelWindow();
    m_profile.window.startupPanel = qvEnums::CatalogStartup;
    ui->actionShowCatalog->setChecked(true);
}

////////////////////////////
//// BrightnessWindow
////////////////////////////
void MainWindow::onActionShowBrightnessWindow_triggered(bool)
{
    if(m_brightnessWindow) {
        onBrightnessWindow_closed();
        return;
    }
    createBrightnessWindow(!m_profile.window.separatePanels);

}

void MainWindow::onBrightnessWindow_closed()
{
    retirePanel(std::exchange(m_brightnessWindow, nullptr), ui->actionShowRetouchWindow, qvEnums::RetouchStartup);
}

void MainWindow::createBrightnessWindow(bool docked)
{
    onBrightnessWindow_closed();
    if (m_pageManager.currentPageContent().isEmpty()) {
        ui->actionShowRetouchWindow->setChecked(false);
        return;
    }
    if (docked)
        closeAllDockedWindow();
    m_brightnessWindow = new BrightnessWindow(this);
    connect(m_brightnessWindow, &BrightnessWindow::closed, this, &MainWindow::onBrightnessWindow_closed);
    connect(m_brightnessWindow, &BrightnessWindow::brightnessChanged, ui->graphicsView, &ImageView::onBrightness_valueChanged);
    m_brightnessWindow->setImageView(ui->graphicsView);
    placePanel(m_brightnessWindow, docked, 200);
    m_profile.window.startupPanel = qvEnums::RetouchStartup;
    ui->actionShowRetouchWindow->setChecked(true);
}

////////////////////////////
//// ExifDialog
////////////////////////////
#define EXIF_DIALOG_WIDTH 280

void MainWindow::onActionOpenExif_triggered()
{
    if (m_exifDialog) {
        onExifDialog_closed();
        return;
    }
    const auto &pages = m_pageManager.currentPageContent();
    if (pages.isEmpty() || !pages.first().exif().ImageWidth) {
        ui->actionOpenExif->setChecked(false);
        return;
    }
    closeAllDockedWindow();

    m_exifDialog = new ExifDialog();
    ui->actionOpenExif->setChecked(true);
    m_exifDialog->setExif(pages.first());
    connect(m_exifDialog, &ExifDialog::closed, this, &MainWindow::onExifDialog_closed);

    ui->catalogSplitter->insertWidget(1, m_exifDialog);
    auto sizes = ui->catalogSplitter->sizes();
    int sum = sizes[0]+sizes[1];
    sizes[1] = EXIF_DIALOG_WIDTH;
    sizes[0] = sum-sizes[1];
    ui->catalogSplitter->setSizes(sizes);
}

void MainWindow::onExifDialog_closed()
{
    retirePanel(std::exchange(m_exifDialog, nullptr), ui->actionOpenExif, qvEnums::NoViewStartup);
}

void MainWindow::onActionFullscreen_triggered()
{
    const bool entering = !isFullScreen();
    emit changingFullscreen(entering);
    ui->graphicsView->setWillFullscreen(entering);
    ui->graphicsView->suspendResizeLayout(true);
    if (!entering) {
        updateFolderVisibility(false);
        if(m_profile.window.showMenuBar)
            menuBar()->show();
        if(m_profile.window.showToolBar)
            ui->mainToolBar->show();
        if(m_profile.window.showPageBar)
            ui->pageFrame->show();
        if(m_profile.window.showStatusBar)
            statusBar()->show();
        ui->actionFullscreen->setChecked(false);
        ui->graphicsView->setCursor(Qt::ArrowCursor);

        if(m_viewerWindowStateMaximized) {
            showMaximized();
        } else {
            showNormal();
        }
        if(!m_profile.slideshow.windowed && ui->graphicsView->isSlideShow())
            ui->graphicsView->toggleSlideShow();
    } else {
        m_viewerWindowStateMaximized = isMaximized();
        updateFolderVisibility(true);
        if(m_profile.window.hideMouseCursorInFullscreen)
            ui->graphicsView->setCursor(Qt::BlankCursor);

        menuBar()->hide();
        ui->mainToolBar->hide();
        ui->pageFrame->hide();
        statusBar()->hide();
        ui->actionFullscreen->setChecked(true);
        showFullScreen();
    }
    ui->graphicsView->suspendResizeLayout(false);
    ui->graphicsView->readyForPaint();
}

void MainWindow::onActionStayOnTop_triggered(bool top)
{
    m_profile.window.stayOnTop = top;
    // Qt's StayOnTop mechanism is not working correctly in Windows.
    // so win32api calling manually
//    if(setStayOnTop(top))
//        return;
    Qt::WindowFlags flags = windowFlags();
    if(top) {
        flags |= Qt::WindowStaysOnTopHint;
    } else {
        flags &= ~Qt::WindowStaysOnTopHint;
    }

    bool full = isFullScreen();
    setWindowFlags(flags);
    if(!full) {
        show();
        return;
    }
    onActionFullscreen_triggered();
    onActionFullscreen_triggered();
}

void MainWindow::setPageCaption(const QString &caption)
{
    m_pageCaption = caption;
    auto *label = ui->statusLabel;
    label->setText(label->fontMetrics().elidedText(caption, Qt::ElideMiddle, label->contentsRect().width()));
}

void MainWindow::onPageManager_pageChanged()
{
    QV_TRACE(Controls);
    const auto position = m_pageManager.navigation();
    if (m_pageManager.comparing()) {
        ui->pageSlider->setEnabled(position.total > 0);
        if (!position.total) {
            const QSignalBlocker updating(ui->pageSlider);
            ui->pageSlider->setMaximum(1);
            ui->pageLabel->clear();
            setPageCaption(tr("No image"));
            setWindowTitle(m_pageCaption + " - " + QCoreApplication::applicationName());
        }
    }
    if (position.total <= 0)
        return;
    {
        const QSignalBlocker updating(ui->pageSlider);
        ui->pageSlider->setMaximum(position.sliderMaximum());
        ui->pageSlider->setValue(position.first + 1);
    }

    updateCaptions();

    if(m_exifDialog && m_pageManager.currentPageCount() > 0) {
        m_exifDialog->setExif(m_pageManager.currentPageContent()[0]);
    }
}

ThumbnailBrowser &MainWindow::thumbnails()
{
    if (!m_thumbnails)
        m_thumbnails = std::make_unique<ThumbnailBrowser>(m_pageManager, this);
    return *m_thumbnails;
}

void MainWindow::onPageManager_volumeChanged(QString path)
{
    ui->actionThumbnailGrid->setEnabled(!m_pageManager.comparing() && m_pageManager.size() > 0);
    if(path.isEmpty() && !m_pageManager.comparing()) {
        if (m_exifDialog)
            onExifDialog_closed();
        on_pageNolongerNeeded_triggered();
        return;
    }
    // A direct open already has a visible image when its index arrives.
    // Avoid scanning the home directory or the pane before that first paint.
    if (m_folderWindow && m_pageManager.isFolder() && m_pageManager.currentPageCount())
        changeFolderPath(path);
    ui->pageSlider->setEnabled(true);
    if(!isFullScreen() && m_profile.window.showPageBar)
        ui->pageFrame->show();
}


void MainWindow::onPageSlider_valueChanged(int value)
{
    m_pageManager.selectPage(value - 1);
}

void MainWindow::on_pageNolongerNeeded_triggered()
{
    setWindowTitle(QString("%1 v%2").arg(qApp->applicationName()).arg(qApp->applicationVersion()));
    ui->pageFrame->hide();
    setPageCaption(tr("Image file was not found. Can't be opened.", "Text to display in the status bar when failed to open the specified Volume"));
}

void MainWindow::onActionAppVersion_triggered()
{
    QMessageBox msgBox(this);
    msgBox.setWindowTitle(tr("About %1").arg(QApplication::applicationName()));
    msgBox.setIcon(QMessageBox::Information);
    msgBox.setTextFormat(Qt::RichText);
    const auto notice = tr("This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; "
                           "without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. "
                           "See the GNU General Public License for more details.");
    const auto message = QStringLiteral("<h1>%1 %2</h1><p>%3&lt;<a href=\"mailto:k.kanryu@gmail.com\">k.kanryu@gmail.com</a>&gt; %4</p>"
                                        "<p><a href=\"https://kanryu.github.io/quickviewer/\">%5</a></p><p>%6</p>")
        .arg(QApplication::applicationName(), QApplication::applicationVersion(), APP_COPYRIGHT,
             tr("All rights reserved.").toHtmlEscaped(), tr("Project website").toHtmlEscaped(), notice.toHtmlEscaped());
    msgBox.setText(message);
    msgBox.exec();
}

void MainWindow::onLanguageSelector_languageChanged(QString language)
{
    m_profile.ui.language = language;
    ui->retranslateUi(this);
    m_shortcuts.bind(*ui);
    if (m_destinations) {
        m_destinations->bindShortcuts(m_shortcuts);
        m_destinations->updateLabels();
    }
    ui->menuLoadBookmark->setTitle(QApplication::translate("MainWindow", "LoadBookmark", Q_NULLPTR));
}

void MainWindow::onLanguageSelector_openTextEditorForLanguage(LanguageInfo info)
{
    qDebug() << "openTextEditorForLanguage:" << info.TextFile;
    QMessageBox msgBox(qApp->activeWindow());
    msgBox.setIcon(QMessageBox::Information);
    msgBox.setTextFormat(Qt::PlainText);
    QDir translationDir(qApp->getTranslationPath());
    //: %1 is the translation file path. %2 is the language menu item.
    msgBox.setText(tr("To use a custom translation, edit %1 in a text editor, save the file, and select %2 again.")
                   .arg(QDir::toNativeSeparators(translationDir.filePath(info.TextFile)), info.Caption));
    msgBox.exec();
}

void MainWindow::onActionRegistAssocs_triggered()
{
#ifdef Q_OS_WIN
    FileAssocDialog dialog(this);
    int result = dialog.exec();
    if(result == QDialog::Rejected) {
    } else {
    }
#endif
}

void MainWindow::onActionRegistAssocsUAC_triggered()
{
    QProcess::startDetached(qApp->getApplicationFilePath("AssociateFilesWithQuickViewer.exe"),
                            QStringList{m_profile.ui.language},
                            QDir::toNativeSeparators(qApp->applicationDirPath()));
}

void MainWindow::onActionContextMenu_triggered()
{
    m_contextMenu->exec(QCursor::pos());
}

void MainWindow::onActionAutoLoaded_triggered(bool autoloaded)
{
    m_profile.files.reopenLast = autoloaded;
}

void MainWindow::onMenuHistory_triggered(QAction *action)
{
    loadVolume(action->data().toString());
}


void MainWindow::resizeEvent(QResizeEvent *e)
{
    if(m_exifDialog && m_exifDialog->parent()) {
        auto sizes = ui->catalogSplitter->sizes();
        int sum = sizes[0]+sizes[1];
        sizes[1] = EXIF_DIALOG_WIDTH;
        sizes[0] = sum-sizes[1];
        ui->catalogSplitter->setSizes(sizes);
    }
    QMainWindow::resizeEvent(e);
}

void MainWindow::onActionOpenVolumeWithProgress_triggered(bool enabled)
{
    m_profile.files.resumeReading = enabled;
}

void MainWindow::onActionShowReadProgress_triggered(bool enabled)
{
    m_profile.folder.showProgress = enabled;
    if(m_folderWindow) {
        m_folderWindow->reset();
    }
}

void MainWindow::onActionSaveReadProgress_triggered(bool enable)
{
    m_profile.files.saveProgress = enable;
}

void MainWindow::onActionSaveFolderViewWidth_triggered(bool enable)
{
    m_profile.folder.saveWidth = enable;
}

void MainWindow::updateCaptions()
{
    QV_TRACE(Captions);
    const auto &pages = ui->graphicsView->pages();
    if (pages.empty())
        return;
    if (m_pageManager.comparing()) {
        updateComparisonCaption();
        return;
    }

    const auto &options = m_profile.window;
    const bool fullPath = options.statusFormat.contains(u"%Q")
            || (options.showStatusBar && options.titleFormat.contains(u"%Q"));
    auto describe = [&](size_t index) {
        const auto &page = pages[index];
        return ImageString::Page{
            .path = page.image().path,
            .fullPath = fullPath ? m_pageManager.currentPagePath(index) : QString(),
            .size = page.image().originalSize, .scale = page.scale(),
            .fileBytes = page.image().fileBytes, .bitmapBytes = quint64(page.image().pixels.sizeInBytes())
        };
    };
    const ImageString caption{
        .volume = m_pageManager.volumePath(),
        .index = m_pageManager.currentPage(), .total = m_pageManager.size(),
        .first = describe(0), .second = pages.size() == 2 ? std::optional(describe(1)) : std::nullopt
    };

    ui->pageLabel->setText(u'(' + caption.numbers() + u')');
    const bool rtl = m_profile.view.rightToLeft;
    auto status = caption.format(options.statusFormat, rtl);
    if (ui->graphicsView->printSizeUnavailable())
        status.prepend(tr("Print size unavailable — showing 1:1") + " · ");
    setPageCaption(status);
    const auto title = options.showStatusBar ? caption.format(options.titleFormat, rtl) : m_pageCaption;
    setWindowTitle(title + " - " + QCoreApplication::applicationName());
}

void MainWindow::updateComparisonCaption()
{
    const auto &panels = ui->graphicsView->pages();
    const auto numbers = QStringLiteral("(%1/%2)").arg(m_pageManager.currentPage() + 1).arg(m_pageManager.size());
    ui->pageLabel->setText(numbers);
    const auto describe = [this](const ImageContent &page) {
        if (page.path.isEmpty())
            return tr("No image");
        const auto name = QFileInfo(page.path).fileName();
        return page.pixels.isNull() ? name : QStringLiteral("%1 (%2×%3)").arg(
            name, QString::number(page.originalSize.width()), QString::number(page.originalSize.height()));
    };
    const auto left = describe(panels[0].image());
    const auto right = describe(panels[1].image());
    auto caption = QStringLiteral("%1%  ·  %2   |   %3").arg(qRound(100 * panels.front().scale())).arg(left, right);
    if (panels.size() == 3)
        caption += QStringLiteral("   |   ") + tr("Difference");
    else if (m_pageManager.comparisonDifference() && panels[0].image().originalSize != panels[1].image().originalSize)
        caption += QStringLiteral("   |   ") + tr("Different sizes");
    setPageCaption(caption);
    setWindowTitle(numbers + ' ' + left + "   |   " + right + " - " + QCoreApplication::applicationName());
}

void MainWindow::compareFolders()
{
    const auto current = m_pageManager.isFolder() ? m_pageManager.realVolumePath() : QString();
    ComparisonDialog dialog(m_profile.comparison, current, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    auto listing = dialog.listing();
    if (ui->graphicsView->isSlideShow())
        ui->graphicsView->toggleSlideShow();
    if (m_profile.files.reopenLast && !m_pageManager.comparing() && m_pageManager.currentPageCount())
        m_profile.files.lastPath = QDir::fromNativeSeparators(m_pageManager.currentPagePath());
    m_profile.comparison = listing.options;
    m_pageManager.compareFolders(std::move(listing));
}

void MainWindow::setComparisonMode(bool active)
{
    ui->actionComparisonDifference->setVisible(active);
    ui->actionComparisonDifference->setChecked(m_pageManager.comparisonDifference());
    // Neither input is the implicit target for a file operation. Book
    // layout and ordering preferences stay intact for the next normal open.
    for (auto *action : {ui->actionDualView, ui->actionRightSideBook, ui->actionFirstImageAsOneView,
                         ui->actionWideImageAsOneView, ui->actionSeparatePagesWhenWideImage,
                         ui->actionShuffleFolder, ui->actionShowSubfolders, ui->actionNextVolume,
                         ui->actionPrevVolume, ui->actionSaveBookmark, ui->actionRenameImageFile,
                         ui->actionRecyclePage, ui->actionDeletePage, ui->actionMailAttachment,
                         ui->actionOpenFiler, ui->actionCopyPage, ui->actionCopyFile, ui->actionCopyAsPath,
                         ui->actionShowRetouchWindow})
        action->setEnabled(!active);
    ui->menu_Sort_by->setEnabled(!active);
    for (auto *action : ui->menu_Sort_by->actions())
        action->setEnabled(!active);
    if (active) {
        if (m_thumbnails)
            m_thumbnails->dismissPreview();
        const QSignalBlocker updating(ui->pageSlider);
        ui->pageSlider->setMaximum(m_pageManager.size());
        ui->pageSlider->setValue(m_pageManager.navigation().first + 1);
        ui->pageLabel->clear();
        setPageCaption(tr("Loading comparison…"));
        setWindowTitle(m_pageCaption + " - " + QCoreApplication::applicationName());
    }
}

void MainWindow::onCatalogWindow_openVolume(QString path)
{
    loadVolume(path);
    setWindowTop(false);
}

void MainWindow::loadVolumeWithAssoc(QString path)
{
    if (auto *dialog = qobject_cast<ComparisonDialog *>(QApplication::activeModalWidget()))
        dialog->reject();
    loadVolume(path);
    setWindowTop(!m_profile.window.raiseOnOpen);
}

void MainWindow::onActionSearchTitleWithOptions_triggered(bool enable)
{
    m_profile.catalog.searchTitleWithOptions = enable;
    if(m_catalogWindow)
        m_catalogWindow->searchByWord();
}

void MainWindow::onActionCatalogTitleWithoutOptions_triggered(bool enable)
{
    m_profile.catalog.titleWithoutOptions = enable;
    if(m_catalogWindow)
        m_catalogWindow->resetViewMode();
}

void MainWindow::onActionShowTagBar_triggered(bool enable)
{
    m_profile.catalog.showTagBar = enable;
    if(m_catalogWindow)
        m_catalogWindow->refreshTagBar();
}

void MainWindow::onActionCatalogIconLongText_triggered(bool enable)
{
    m_profile.catalog.iconLongText = enable;
    if(m_catalogWindow)
        m_catalogWindow->resetViewMode();
}

void MainWindow::onActionSaveCatalogViewWidth_triggered(bool enable)
{
    m_profile.catalog.saveWidth = enable;
}

void MainWindow::onActionTurnPageOnLeft_triggered()
{
    if(m_profile.view.rightToLeft)
        ui->actionNextPage->trigger();
    else
        ui->actionPrevPage->trigger();
}

void MainWindow::onActionTurnPageOnRight_triggered()
{
    if(m_profile.view.rightToLeft)
        ui->actionPrevPage->trigger();
    else
        ui->actionNextPage->trigger();
}

void MainWindow::onActionOpenfolder_triggered()
{
    const auto filter = tr("All Files (*.*);;Images (%1);;Archives (%2)",
                           "The two placeholders contain image and archive filename patterns")
        .arg("*." + ImageFormats::extensions().join(" *."),
             "*." + IFileLoader::archiveExtensions().join(" *."));
    QString folder = QFileDialog::getOpenFileName(
                this,
                tr("Select an image or archive", "Title of the dialog displayed when opening a file with OpenFileFolder"),
                m_profile.files.lastFolder,
                filter);
//    QFileDialog dialog = QFileDialog(this, tr("Open a image folder"));
//    if(dialog.exec()) {
    if(folder.length() > 0) {
        //qDebug() << folder;
//        QDir dir(folder);
//        if(dir.exists())
//            loadVolume(folder);
        loadVolume(folder);
        m_profile.files.lastFolder = folder;
    }
}

void MainWindow::onActionShowToolBar_triggered(bool showToolBar)
{
    if(showToolBar)
        ui->mainToolBar->show();
    else
        ui->mainToolBar->hide();
    m_profile.window.showToolBar = showToolBar;
}

void MainWindow::onActionShowPageBar_triggered(bool showSliderBar)
{
    if(showSliderBar)
        ui->pageFrame->show();
    else
        ui->pageFrame->hide();
    m_profile.window.showPageBar = showSliderBar;
}

void MainWindow::onActionShowStatusBar_triggered(bool showStatusBar)
{
    m_profile.window.showStatusBar = showStatusBar;
    ui->statusBar->setVisible(showStatusBar);
    updateCaptions();
}

void MainWindow::onActionShowMenuBar_triggered(bool showMenuBar)
{
    if(showMenuBar) {
        if(m_profile.window.showToolBar) ui->mainToolBar->hide();
        menuBar()->show();
        if(m_profile.window.showToolBar) ui->mainToolBar->show();
    }
    else
        menuBar()->hide();
    m_profile.window.showMenuBar = showMenuBar;

}

DestinationActions &MainWindow::destinations()
{
    if (!m_destinations)
        m_destinations = std::make_unique<DestinationActions>(this, *ui, m_shortcuts, m_pageManager,
                                                              m_profile.files.destinations);
    return *m_destinations;
}

void MainWindow::onActionOpenKeyConfig_triggered()
{
    destinations(); // Include unconfigured slots in the shortcut editor.
    m_shortcuts.reload();
    resetShortcutKeys();
    KeyConfigDialog dialog(m_shortcuts.keys, this, [this](auto &edits) {
        if (!m_shortcuts.commit(&ViewerShortcuts::keys, edits))
            return false;
        resetShortcutKeys();
        return true;
    });
    dialog.exec();
    if (dialog.savedOnClose())
        showShortcutsSaved();
}

void MainWindow::onActionOpenMouseConfig_triggered()
{
    destinations();
    m_shortcuts.reload();
    resetShortcutKeys();
    MouseConfigDialog dialog(m_shortcuts.mouse, this, [this](auto &edits) {
        return m_shortcuts.commit(&ViewerShortcuts::mouse, edits);
    });
    dialog.exec();
    if (dialog.savedOnClose())
        showShortcutsSaved();
}

void MainWindow::showShortcutsSaved()
{
    const auto message = QCoreApplication::translate("ShortcutDialog", "Shortcuts saved.");
    if (ui->statusBar->isVisible())
        ui->statusBar->showMessage(message, 2500);
    else
        QToolTip::showText(mapToGlobal(QPoint(24, 48)), message, this, {}, 2500);
}

void MainWindow::onActionOpenOptionsDialog_triggered()
{
    OptionsDialog dialog(this);
    QColor back = m_profile.view.background;
    QColor back2 = m_profile.view.alternateBackground;
    bool checkered = m_profile.view.checkered;
    if(dialog.exec() == QDialog::Accepted) {
        dialog.reflectResults();
        if(m_pageManager.size() > 0)
            onPageManager_pageChanged();
        if(back != m_profile.view.background
           || back2 != m_profile.view.alternateBackground
           || checkered != m_profile.view.checkered) {
            ui->graphicsView->resetBackgroundColor();
        }
    }
}

void MainWindow::onActionBeginAsFullscreen_triggered(bool enable)
{
    m_profile.window.startFullscreen = enable;
}

void MainWindow::onActionShowPanelSeparateWindow_triggered(bool enable)
{
    m_profile.window.separatePanels = enable;
    if(m_folderWindow)
        createFolderWindow(!m_profile.window.separatePanels);
    if(m_catalogWindow)
        createCatalogWindow(!m_profile.window.separatePanels);
    if (m_brightnessWindow)
        createBrightnessWindow(!enable);
}

template<typename MenuTypePtr>
static void setMenuAndSubmenuFont(MenuTypePtr parent, QFont font)
{
    parent->setFont(font);
    foreach(QObject* obj , parent->children()) {
        QMenu* menu = dynamic_cast<QMenu*>(obj);
        if(menu)
            setMenuAndSubmenuFont(menu, font);
    }
}


void MainWindow::onActionLargeToolbarIcons_triggered(bool enable)
{
    m_profile.window.largeToolbarIcons = enable;
    ui->mainToolBar->setIconSize(
        enable ? QSize(qvEnums::Large2Icon, qvEnums::Large2Icon)
               : QSize(qvEnums::NormalIcon, qvEnums::NormalIcon));
    int fontsize = enable ? (int)(1.5*m_menubarFontSize) : m_menubarFontSize;
    m_fullscreenButton->setIconSize(QSize(2*fontsize, 2*fontsize));
    QFont font = ui->menuBar->font();
    font.setPointSize(fontsize);

    setMenuAndSubmenuFont(ui->menuBar, font);
    setMenuAndSubmenuFont(m_contextMenu, font);
	ui->pageLabel->setFont(font);
	ui->pageLabel->setMinimumWidth(fontsize * 10);
	if (enable) {
//		int sliderHeight = (int)(1.5*m_pageSliderHeight);
		ui->pageSlider->setMinimumHeight(m_pageSliderHeight);
		if (ui->pageFrame->isVisible()) {
			ui->pageFrame->setVisible(false);
			ui->pageFrame->setVisible(true);
		}
	}
	else {
		ui->pageSlider->setMinimumHeight(0);
    }
}

void MainWindow::onActionProjectWeb_triggered()
{
    QUrl url = QString("https://kanryu.github.io/quickviewer/");
    QDesktopServices::openUrl(url);
}

void MainWindow::onActionCheckVersion_triggered()
{
    // The fork's release history is readable without scripts or a cross-site version lookup.
    QDesktopServices::openUrl(QUrl("https://raw.githubusercontent.com/juhaase/quickviewer/master/CHANGELOG.md"));
}

void MainWindow::onActionExitApplicationOrFullscreen_triggered()
{
    if(m_catalogWindow) {
        onCatalogWindow_closed();
        return;
    }
    if(isFullScreen())
        ui->actionFullscreen->trigger();
    else
        ui->actionExit->trigger();
}

void MainWindow::onActionMailAttachment_triggered()
{
    if(m_pageManager.isArchive())
        return;
    QString path = m_pageManager.currentPagePath();
    if(!path.length())
        return;
    setMailAttachment(path);
}

void MainWindow::onActionRenameImageFile_triggered()
{
    if(!m_pageManager.isFolder() || m_pageManager.currentPageCount() == 0)
        return;
    RenameDialog dialog(this, m_pageManager.realVolumePath(), m_pageManager.currentPageName());
    if(dialog.exec() == QDialog::Accepted) {
        m_pageManager.loadVolume(QDir(m_pageManager.realVolumePath()).absoluteFilePath(dialog.newName()));
    }
}

void MainWindow::onActionConfirmDeletePage_triggered(bool enable)
{
    m_profile.files.confirmDelete = enable;
}

void MainWindow::onActionRecyclePage_triggered()
{
    removeCurrentPage(true);
}

void MainWindow::onActionDeletePage_triggered()
{
    removeCurrentPage(false);
}

void MainWindow::removeCurrentPage(bool recycle)
{
    if (!m_pageManager.isFolder() || !m_pageManager.currentPageCount())
        return;
    const auto path = m_pageManager.currentPagePath();
    if (path.isEmpty())
        return;
    if (m_profile.files.confirmDelete) {
        QMessageBox box(this);
        box.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
        box.setDefaultButton(QMessageBox::Cancel);
        box.setWindowTitle(tr("Confirmation", "Confirm deleting image file on MessageBox title"));
        const auto question = recycle
            ? tr("Are you sure you want to move the image to Recycle Bin?", "Confirm putting displayed file in Recycle Box Message Box body")
            : tr("Are you sure you want to delete this image?", "Confirm deleting image file on Message Box body");
        box.setTextFormat(Qt::RichText);
        box.setText(QString("<h2>%1</h2><p>%2</p>").arg(question.toHtmlEscaped(), path.toHtmlEscaped()));
        const auto image = m_pageManager.currentPageContent().first().pixels;
        box.setIconPixmap(QPixmap::fromImage(image.scaled(100, 100, Qt::KeepAspectRatio)));
        if (box.exec() != QMessageBox::Ok)
            return;
    }

    QFile file(path);
    if (recycle ? file.moveToTrash() : file.remove()) {
        m_pageManager.reloadVolumeAfterRemoveImage();
    } else {
        const auto title = recycle ? tr("Could not move the image to the Recycle Bin") : tr("Could not delete the image");
        QMessageBox::warning(this, title, path + "\n" + file.errorString());
    }
}

void MainWindow::onActionMaximizeOrNormal_triggered()
{
    if(isFullScreen()) {
        ui->actionFullscreen->trigger();
    } else if(isMaximized()) {
        showNormal();
    } else {
        showMaximized();
    }
}

void MainWindow::onActionRestoreWindowState_triggered(bool saveState)
{
    m_profile.window.restore = saveState;
}

void MainWindow::onActionSlideShow_triggered(bool)
{
    if(m_pageManager.size() == 0)
        return;
    if(!m_profile.slideshow.windowed && !isFullScreen())
        ui->actionFullscreen->trigger();
    ui->graphicsView->toggleSlideShow();
}

void MainWindow::onSlideShowStopped()
{
    ui->actionSlideShow->setChecked(false);
}

void MainWindow::onActionSaveBookmark_triggered()
{
    if(!m_pageManager.currentPageCount())
        return;
    m_profile.bookmarks.remember(m_pageManager.currentPagePath());
    ui->statusBar->showMessage(tr("Bookmark Saved."));
}

void MainWindow::onActionClearBookmarks_triggered()
{
    m_profile.bookmarks.items.clear();
}

void MainWindow::onActionLoadBookmark_triggered()
{
    QWidget* widget = ui->mainToolBar->widgetForAction(ui->actionLoadBookmark);

    QPoint p = widget->mapToGlobal(QPoint(0, widget->height()));
    ui->menuLoadBookmark->exec(p);
}

void MainWindow::onMenuLoadBookmark_triggered(QAction *action)
{
    if(action == ui->actionClearBookmarks) {
        return;
    }
    loadVolume(action->data().toString(), true);
}
