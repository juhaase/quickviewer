#include "imageformats.h"
#include <QtWidgets>


#include "mainwindow.h"
#include "imageview.h"
#include "ui_mainwindow.h"
#include "fileloaderdirectory.h"
#include "qv_init.h"
#include "qvapplication.h"
#include "keyconfigdialog.h"
#include "mouseconfigdialog.h"
#include "optionsdialog.h"
#include "catalogwindow.h"
#include "folderwindow.h"
#include "renamedialog.h"
#include "exifdialog.h"
#include "exif.h"
#include "qmousesequence.h"
#include "fileloader.h"
#include "qinnerframe.h"
#include "brightnesswindow.h"
#include <utility>

#ifdef Q_OS_WIN
#include "fileassocdialog.h"
#endif

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_profile(qApp->profile())
    , m_shortcuts(qApp->getFilePathOfApplicationSetting(APP_INI))
    , m_viewerWindowStateMaximized(false)
    , m_onWindowClosing(false)
    , m_pageManager(this, m_profile, *qApp->bookshelfManager())
    , m_imageString(m_profile)
    , m_folderWindow(nullptr)
    , m_catalogWindow(nullptr)
    , m_brightnessWindow(nullptr)
    , m_exifDialog(nullptr)
{
    ui->setupUi(this);
    m_menubarFontSize = ui->menuBar->font().pointSize();
	m_pageSliderHeight = ui->pageSlider->height();
    m_imageString.initialize(&m_pageManager, ui->graphicsView);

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

    ui->graphicsView->setPageManager(&m_pageManager);
    setAcceptDrops(true);

    m_shortcuts.bind(*ui);
    ui->graphicsView->setViewerShortcuts(m_shortcuts);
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
        if (m_profile.files.order != order) {
            m_profile.files.order = order;
            m_pageManager.sort(order);
        }
    });
    switch(m_profile.view.fitMode) {
    case qvEnums::FitToRect: ui->actionFitToWindow->setChecked(true); break;
    case qvEnums::FitToWidth: ui->actionFitToWidth->setChecked(true); break;
    default:break;
    }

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
    ui->pageFrame->hide();

    // History
    makeHistoryMenu();
    connect(ui->menuHistory, SIGNAL(triggered(QAction*)), this, SLOT(onMenuHistory_triggered(QAction*)) );

    // Bookmarks
    makeBookmarkMenu();
    ui->actionLoadBookmark->setMenu(ui->menuLoadBookmark);
    connect(ui->menuLoadBookmark, SIGNAL(triggered(QAction*)), this, SLOT(onMenuLoadBookmark_triggered(QAction*)) );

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
            m_catalogWindow->resetVolumes();
    });

    ui->statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    ui->statusBar->addPermanentWidget(ui->statusLabel, 1);
    ui->statusLabel->installEventFilter(this);
    setPageCaption(tr("Any folder or archive is not loaded.", "The text of the status bar to be displayed when there is no image to be displayed immediately after the application is activated"));

    // Shader
    ui->actionShaderBilinearBeforeCpuBicubic->setVisible(false);
#ifdef QV_WITHOUT_OPENGL
    ui->actionShaderBicubic->setVisible(false);
    ui->actionShaderLanczos->setVisible(false);
#endif
    bindChoices(m_profile.shader.effect, {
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
        {ui->actionShaderCpuLanczos4, qvEnums::CpuLanczos4},
    }, [this](qvEnums::ShaderEffect effect) {
        m_profile.shader.effect = effect;
        ui->graphicsView->readyForPaint();
    });
#ifndef QV_WITH_LUMINOR
    ui->actionShowRetouchWindow->setVisible(false);
#endif
    ui->graphicsView->installEventFilter(this);
    ui->mainToolBar->installEventFilter(this);
    ui->pageFrame->installEventFilter(this);

    connect(&m_pageManager, SIGNAL(pageChanged()), this, SLOT(onPageManager_pageChanged()));
    connect(&m_pageManager, SIGNAL(volumeChanged(QString)), this, SLOT(onPageManager_volumeChanged(QString)));
    connect(ui->graphicsView, SIGNAL(scrollModeChanged(bool)), this, SLOT(onScrollModeChanged(bool)));
    connect(ui->graphicsView, SIGNAL(zoomingChanged()), this, SLOT(onPageManager_pageChanged()));
    connect(ui->graphicsView, SIGNAL(fittingChanged(qvEnums::FitMode)), this, SLOT(onGraphicsView_fittingChanged(qvEnums::FitMode)));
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

    // when drop a folder/archive icon to this app
    if(qApp->arguments().length() >= 2) {
        loadVolume(qApp->arguments().last());
        setWindowTop(!m_profile.window.raiseOnOpen);
        return;
    }
    // auto restore
    if(m_profile.files.reopenLast && !m_profile.files.lastPath.isEmpty()) {
        QString bookmark = m_profile.files.lastPath;
        loadVolume(bookmark, true);
        makeBookmarkMenu();
    }
}


MainWindow::~MainWindow()
{
    if(m_profile.files.reopenLast && m_pageManager.currentPageCount() > 0) {
        QString path = QDir::fromNativeSeparators(m_pageManager.currentPagePath());
        m_profile.files.lastPath = path;
    }
    m_shortcuts.save();
    delete ui;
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
static bool needContextMenu = false;

void MainWindow::wheelEvent(QWheelEvent *e)
{
    int delta_y = e->angleDelta().y();
    int delta = delta_y < 0 ? -Q_MOUSE_DELTA : delta_y > 0 ? Q_MOUSE_DELTA : 0;
    QMouseValue mv(QKeySequence(e->modifiers()), e->buttons(), delta);
    QAction* action = m_shortcuts.actionFor(mv);
    if(e->buttons() & Qt::RightButton)
        needContextMenu = false;
    if(action == ui->actionZoomIn || action == ui->actionZoomOut) {
        action->trigger();
        e->accept();
        return;
    }
    if(ui->graphicsView->isScrollMode() && !m_profile.view.scrollWithCursor)
        return;
    if(action) {
        action->trigger();
        e->accept();
        return;
    }
    QMainWindow::wheelEvent(e);
}

/**
 * @brief Support for Customized Shortcut Keys
 */
void MainWindow::keyPressEvent(QKeyEvent *event)
{
    QKeySequence seq(event->key() | event->modifiers());
    qDebug() << seq.toString() << focusWidget();

    if(this->focusWidget() != ui->graphicsView)
        return;
    if(ui->graphicsView->isScrollMode() && !m_profile.view.scrollWithCursor) {
        if(seq.toString()=="Left") {
            ui->graphicsView->horizontalScrollBar()->setValue(ui->graphicsView->horizontalScrollBar()->value()-300);
            return;
        }
        if(seq.toString()=="Right") {
            ui->graphicsView->horizontalScrollBar()->setValue(ui->graphicsView->horizontalScrollBar()->value()+300);
            return;
        }
        if(seq.toString()=="Up") {
            ui->graphicsView->verticalScrollBar()->setValue(ui->graphicsView->verticalScrollBar()->value()-300);
            return;
        }
        if(seq.toString()=="Down") {
            ui->graphicsView->verticalScrollBar()->setValue(ui->graphicsView->verticalScrollBar()->value()+300);
            return;
        }
    }

    QAction* action = m_shortcuts.actionFor(seq);
    if(action) {
        action->trigger();
        event->accept();
        return;
    }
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
    QKeyEvent *keyEvent = NULL;//event data, if this is a keystroke event
    QMouseEvent *mouseEvent = NULL;//event data, if this is a keystroke event
    //QDragEnterEvent  *dragEnterEvent = NULL;//event data, if this is a keystroke event
    //QDropEvent *dropEvent = NULL;//event data, if this is a keystroke event

//    if(obj == ui->graphicsView) {
//        qDebug() << "graphicsView <= " << event->type();
//    } else {
//        qDebug() << obj << " <= " << event->type();
//    }

    switch (event->type()) {
    case QEvent::ShortcutOverride:
        return true;
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        if (obj == ui->graphicsView) {
            touchEvent(static_cast<QTouchEvent *>(event));
            event->accept();
            return true;
        }
        break;
	case QEvent::KeyPress:
        if(obj == ui->graphicsView) {
            keyEvent = dynamic_cast<QKeyEvent*>(event);
            this->keyPressEvent(keyEvent);
            return true;
        }
        break;
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
        if(obj == ui->graphicsView) {
            mouseEvent = dynamic_cast<QMouseEvent*>(event);
            // tap left/right of window
            if(mouseEvent->button() == Qt::LeftButton) {
                if(ui->graphicsView->hoverState() == Qt::AnchorLeft) {
                    ui->actionTurnPageOnLeft->triggered();
                    return true;
                }
                if(ui->graphicsView->hoverState() == Qt::AnchorRight) {
                    ui->actionTurnPageOnRight->triggered();
                    return true;
                }
            }
            // The ContextMenu event is valid only when RightButton is pushed alone
            // and it is invalidated when the other button is pushed or the wheel moves
            if(mouseEvent->buttons() == Qt::RightButton)
                needContextMenu = true;
            if((mouseEvent->buttons() & Qt::RightButton) && (mouseEvent->buttons() & ~Qt::RightButton))
                needContextMenu = false;
            QMouseValue mv(QKeySequence(qApp->keyboardModifiers()), mouseEvent->buttons(), 0);
            // Processed in ContextMenu event
            if(mv.Key == "+::RightButton")
                break;
            // If isScrollMode () is enabled, priority is given to screen drag scroll
            if(mv.Key == "+::LeftButton" && ui->graphicsView->isScrollMode())
                break;
            QAction* action = m_shortcuts.actionFor(mv);
            if(action) {
                action->trigger();
                return true;
            }
        }
        break;
    // ContextMenu event occurs when releasing the RightButton
    case QEvent::ContextMenu:
        if(obj == ui->graphicsView) {
//            QContextMenuEvent *contextMenuEvent = dynamic_cast<QContextMenuEvent*>(event);
//            qDebug() << contextMenuEvent;
            QMouseValue mv(QKeySequence(qApp->keyboardModifiers()), Qt::RightButton, 0);
            QAction* action = m_shortcuts.actionFor(mv);
            if(action && needContextMenu) {
                action->trigger();
                needContextMenu = false;
            }
            return true;
        }
        if(obj == ui->mainToolBar) {
            return true;
        }
        break;
    case QEvent::Leave:
        if(obj == ui->mainToolBar && isFullScreen()) {
            ui->mainToolBar->hide();
            return true;
        }
        if(obj == ui->pageFrame && isFullScreen()) {
            ui->pageFrame->hide();
            return true;
        }
        break;
    default:
        break;
    }
    return QObject::eventFilter(obj, event);
}

void MainWindow::loadVolume(const QString &path, bool allowSpread)
{
    if (m_pageManager.loadVolume(path, allowSpread)) {
        changeFolderPath(m_pageManager.volumePath());
        return;
    }

    if(changeFolderPath(path))
        return;

    createFolderWindow(true, path);
    setPageCaption(tr("Image file not found. Can't be opened", "Text to display in the status bar when failed to open the specified Volume"));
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

void MainWindow::setThumbnailManager(ThumbnailManager *manager)
{
    m_thumbManager = manager;

    switch(m_profile.window.startupPanel) {
    case qvEnums::NoViewStartup: break;
    case qvEnums::FolderStartup: createFolderWindow(!m_profile.window.separatePanels); break;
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
    makeHistoryMenu();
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
void MainWindow::onActionShowFolder_triggered()
{
    if(m_folderWindow) {
        onFolderWindow_closed();
        return;
    }
    createFolderWindow(!m_profile.window.separatePanels);
}

void MainWindow::onFolderWindow_closed()
{
    if (m_folderWindow)
        disconnect(&m_pageManager, &PageManager::volumeChanged, m_folderWindow, &FolderWindow::onPageManager_volumeChanged);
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
    m_folderWindow = new FolderWindow(this, ui);
    m_folderWindow->setFolderPath(oldpath, false);
    connect(m_folderWindow, &FolderWindow::closed, this, &MainWindow::onFolderWindow_closed);
    connect(m_folderWindow, &FolderWindow::openVolume, this, &MainWindow::onFolderWindow_openVolume);
    connect(&m_pageManager, &PageManager::volumeChanged, m_folderWindow, &FolderWindow::onPageManager_volumeChanged);
    placePanel(m_folderWindow, docked, m_profile.folder.saveWidth ? m_profile.folder.width : 200);
    if (docked)
        m_folderWindow->setAsInnerWidget();
    else
        m_folderWindow->setAsToplevelWindow();
    m_profile.window.startupPanel = qvEnums::FolderStartup;
    ui->actionShowFolder->setChecked(true);
}

bool MainWindow::changeFolderPath(QString path)
{
    if(!m_folderWindow)
        return false;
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
    m_catalogWindow = new CatalogWindow(this, ui);
    m_catalogWindow->setThumbnailManager(m_thumbManager);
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
    qDebug() << "on_fullscreen_triggered";
    if(isFullScreen()) {
        emit changingFullscreen(false);
        ui->graphicsView->setWillFullscreen(false);
        ui->graphicsView->skipRisizeEvent(true);
        if(m_profile.window.showMenuBar)
            menuBar()->show();
        if(m_profile.window.showToolBar)
            ui->mainToolBar->show();
        if(m_profile.window.showPageBar)
            ui->pageFrame->show();
        if(m_profile.window.showStatusBar)
            statusBar()->show();
        ui->actionFullscreen->setChecked(false);
        ui->graphicsView->skipRisizeEvent(false);
        ui->graphicsView->setCursor(Qt::ArrowCursor);

        if(m_viewerWindowStateMaximized) {
            showMaximized();
        } else {
            showNormal();
        }
        if(!m_profile.slideshow.windowed && ui->graphicsView->isSlideShow())
            ui->graphicsView->toggleSlideShow();
    } else {
        emit changingFullscreen(true);
        ui->graphicsView->setWillFullscreen(true);
        ui->graphicsView->skipRisizeEvent(true);
        m_viewerWindowStateMaximized = isMaximized();
        if(m_profile.window.hideMouseCursorInFullscreen)
            ui->graphicsView->setCursor(Qt::BlankCursor);

        menuBar()->hide();
        ui->mainToolBar->hide();
        ui->pageFrame->hide();
        statusBar()->hide();
        ui->actionFullscreen->setChecked(true);
        showFullScreen();
    }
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

void MainWindow::onGraphicsView_fittingChanged(qvEnums::FitMode mode)
{
    ui->actionFitting->setChecked(m_profile.view.fitting);
    ui->actionFitToWindow->setChecked(mode == qvEnums::FitToRect);
    ui->actionFitToWidth->setChecked(mode == qvEnums::FitToWidth);
}

void MainWindow::setPageCaption(const QString &caption)
{
    m_pageCaption = caption;
    auto *label = ui->statusLabel;
    label->setText(label->fontMetrics().elidedText(caption, Qt::ElideMiddle, label->contentsRect().width()));
}

void MainWindow::onPageManager_pageChanged()
{
    //qDebug() << "on_pageChanged_triggered";
    const auto position = m_pageManager.navigation();
    if (position.total <= 0)
        return;
    ui->pageLabel->setText(m_pageManager.currentPageNumAsString());
    {
        const QSignalBlocker updating(ui->pageSlider);
        ui->pageSlider->setMaximum(position.sliderMaximum());
        ui->pageSlider->setValue(position.first + 1);
    }

    setPageCaption(m_imageString.getStatusBarText());
    resetVolumeCaption();

    if(m_exifDialog && m_pageManager.currentPageCount() > 0) {
        m_exifDialog->setExif(m_pageManager.currentPageContent()[0]);
    }
}

void MainWindow::onPageManager_volumeChanged(QString path)
{
    if(path.isEmpty()) {
        if (m_exifDialog)
            onExifDialog_closed();
        on_pageNolongerNeeded_triggered();
        return;
    }
    if(!m_profile.files.disableHistory)
        m_profile.history.remember(path);
    if(!isFullScreen() && m_profile.window.showPageBar)
        ui->pageFrame->show();

    resetVolumeCaption();
    makeHistoryMenu();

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
    msgBox.setWindowTitle(QString("about %1").arg(QApplication::applicationName()));
    msgBox.setIcon(QMessageBox::Information);
    msgBox.setTextFormat(Qt::RichText);
//    msgBox.setText(QApplication::applicationVersion());
    QString message = QString("<h1>%1 %2</h1><p>%3&lt;<a href=\"mailto:k.kanryu@gmail.com\">k.kanryu@gmail.com&gt;</a> All rights reserved.</p>"
                              "<p>Project Webpage: <a href=\"https://kanryu.github.io/quickviewer/\">https://kanryu.github.io/quickviewer/</a></p>"
                              "<p>This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.</p>")
            .arg(QApplication::applicationName())
            .arg(QApplication::applicationVersion())
            .arg(APP_COPYRIGHT);
    msgBox.setText(message);
    msgBox.exec();
}

void MainWindow::onLanguageSelector_languageChanged(QString language)
{
    m_profile.ui.language = language;
    ui->retranslateUi(this);
    ui->menuLoadBookmark->setTitle(QApplication::translate("MainWindow", "LoadBookmark", Q_NULLPTR));
}

void MainWindow::onLanguageSelector_openTextEditorForLanguage(LanguageInfo info)
{
    qDebug() << "openTextEditorForLanguage:" << info.TextFile;
    QMessageBox msgBox(qApp->activeWindow());
    msgBox.setIcon(QMessageBox::Information);
    msgBox.setTextFormat(Qt::RichText);
    QDir translationDir(qApp->getTranslationPath());
    QString message = QString("<p>You can translate QuickViewer with a text editor!</p>"
                              "<p>1. Open the file <b>\"%1\"</b><br />2. Save the file<br />3. Select 'UserLanguage' again.</p>")
            .arg(translationDir.filePath(info.TextFile));

    msgBox.setText(message);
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
                            QStringList(),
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

void MainWindow::touchEvent(QTouchEvent *event)
{
    auto *view = ui->graphicsView;
    const auto &points = event->points();
    if (event->type() == QEvent::TouchCancel || points.isEmpty()) {
        if (m_touch.scaling)
            view->setTransform(m_touch.transform);
        m_touch = {};
        m_twoFingerTap.invalidate();
        return;
    }
    const auto &first = points.first();
    if (event->type() == QEvent::TouchBegin) {
        m_touch = {};
        m_touch.scroll = {view->horizontalScrollBar()->value(), view->verticalScrollBar()->value()};
        m_touch.transform = view->transform();
    } else if (!m_touch.count) {
        return; // A cancelled gesture may still deliver releases.
    }
    m_touch.count = qMax(m_touch.count, int(points.size()));
    const auto start = first.pressPosition();
    const auto end = first.position();
    const auto delta = end - start;
    const QRectF middle(view->width() * 0.25, view->height() * 0.25,
                        view->width() * 0.5, view->height() * 0.5);
    if (event->type() == QEvent::TouchUpdate && middle.contains(start)) {
        if (m_touch.count == 1) {
            view->horizontalScrollBar()->setValue(m_touch.scroll.x() - qRound(delta.x()));
            view->verticalScrollBar()->setValue(m_touch.scroll.y() - qRound(delta.y()));
        } else if (m_touch.count == 2 && points.size() == 2) {
            const auto &last = points.last();
            const QLineF initial(start, last.pressPosition());
            const QLineF current(end, last.position());
            if (initial.isNull() || current.isNull())
                return;
            const auto movement = delta - (last.position() - last.pressPosition());
            if (m_touch.scaling || QPointF::dotProduct(movement, movement) > 1000) {
                m_touch.scaling = true;
                const auto scale = current.length() / initial.length();
                auto transform = m_touch.transform;
                view->setTransform(transform.scale(scale, scale).rotate(current.angleTo(initial)));
            }
        }
    }
    if (event->type() != QEvent::TouchEnd)
        return;

    const auto gesture = std::exchange(m_touch, {});
    const bool bottom = end.y() > view->height() * 0.75;
    if (gesture.count == 2 && !gesture.scaling && delta.manhattanLength() <= 30) {
        if (m_twoFingerTap.isValid() && m_twoFingerTap.elapsed() <= QApplication::doubleClickInterval()) {
            view->resetViewportFactors();
            m_twoFingerTap.invalidate();
        } else {
            m_twoFingerTap.start();
        }
        return;
    }
    m_twoFingerTap.invalidate();
    if (gesture.count == 1 && bottom) {
        if (delta.x() > 30)
            ui->actionTurnPageOnLeft->trigger();
        else if (delta.x() < -30)
            ui->actionTurnPageOnRight->trigger();
    } else if (gesture.count == 2 && !gesture.scaling) {
        if (delta.y() < -30 && end.y() < view->height() * 0.25)
            ui->actionFullscreen->trigger();
        else if (delta.x() > 30 && bottom)
            ui->actionNextOnePage->trigger();
        else if (delta.x() < -30 && bottom)
            ui->actionPrevOnePage->trigger();
    }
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

void MainWindow::resetVolumeCaption()
{
    m_volumeCaption = m_imageString.getTitleBarText();
    setWindowTitle(m_volumeCaption);
}

void MainWindow::onCatalogWindow_openVolume(QString path)
{
    loadVolume(path);
    setWindowTop(false);
}

void MainWindow::loadVolumeWithAssoc(QString path)
{
    loadVolume(path);
    setWindowTop(!m_profile.window.raiseOnOpen);
}

void MainWindow::onActionSearchTitleWithOptions_triggered(bool enable)
{
    m_profile.catalog.searchTitleWithOptions = enable;
    if(m_catalogWindow)
        m_catalogWindow->resetVolumes();
}

void MainWindow::onActionCatalogTitleWithoutOptions_triggered(bool enable)
{
    m_profile.catalog.titleWithoutOptions = enable;
    if(m_catalogWindow)
        m_catalogWindow->searchByWord(true);
}

void MainWindow::onActionShowTagBar_triggered(bool enable)
{
    m_profile.catalog.showTagBar = enable;
    if(m_catalogWindow)
        m_catalogWindow->on_showTagBar_triggered(enable);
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
                tr("Please select the image or archive", "Title of the dialog displayed when opening a file with OpenFileFolder"),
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
    if(showStatusBar) {
        setWindowTitle(m_volumeCaption);
        ui->statusBar->show();
        setPageCaption(m_pageCaption);
    } else {
        ui->statusBar->hide();
        setWindowTitle(m_pageCaption);
    }
    m_profile.window.showStatusBar = showStatusBar;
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

void MainWindow::onActionOpenKeyConfig_triggered()
{
    KeyConfigDialog dialog(m_shortcuts.keys, this);
    int result = dialog.exec();
    if(result == QDialog::Accepted) {
        m_shortcuts.keys = dialog.keyActions();
        resetShortcutKeys();
    }
}

void MainWindow::onActionOpenMouseConfig_triggered()
{
    MouseConfigDialog dialog(m_shortcuts.mouse, this);
    int result = dialog.exec();
    if(result == QDialog::Accepted) {
        m_shortcuts.mouse = dialog.mouseActions();
    }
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
        const auto image = m_pageManager.currentPageContent().first().Image;
        box.setIconPixmap(QPixmap::fromImage(image.scaled(100, 100, Qt::KeepAspectRatio)));
        if (box.exec() != QMessageBox::Ok)
            return;
    }

    QFile file(path);
    if (recycle ? file.moveToTrash() : file.remove()) {
        m_pageManager.reloadVolumeAfterRemoveImage();
    } else {
        const auto title = recycle ? tr("Could not move image to Recycle Bin") : tr("Could not delete image");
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
    makeBookmarkMenu();
    ui->statusBar->showMessage(tr("Bookmark Saved."));
}

void MainWindow::onActionClearBookmarks_triggered()
{
    m_profile.bookmarks.items.clear();
    makeBookmarkMenu();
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
