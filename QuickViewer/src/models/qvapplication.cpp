#include <QtGui>

#include "qvapplication.h"
#include "qv_init.h"
#include "ui_mainwindow.h"

QVApplication::QVApplication(int &argc, char **argv)
    : QApplication(argc, argv)
    , m_innerFrameShowing(false)
    , m_bookshelfManager(nullptr)
    , m_languageSelector("quickviewer_", getTranslationPath())
    , m_qtbaseLanguageSelector("qt_", getTranslationPath())
{
    setApplicationVersion(APP_VERSION);
    setApplicationName(APP_NAME);
    //setOrganizationName(APP_ORGANIZATION);
//    qDebug() << "TranslationsPath" << QLibraryInfo::location(QLibraryInfo::TranslationsPath);

#ifdef Q_OS_WIN
    m_settingsDirectory = settingsDirectory(applicationDirPath());
#endif

    m_languageSelector.initialize();
    m_qtbaseLanguageSelector.copyLanguages(m_languageSelector.Languages());
    // Text translations are optional. A preference for an installed text
    // file must not disable binary translations for other languages.
    const QDir translations(getTranslationPath());
    for (auto &language : m_languageSelector.Languages()) {
        if (!language.OpenTextEditor && !language.TextFile.isEmpty() && !translations.exists(language.TextFile))
            language.TextFile.clear();
    }
    connect(&m_languageSelector, SIGNAL(languageChanged(QString)), &m_qtbaseLanguageSelector, SLOT(resetTranslator(QString)));
    registDefaultKeyMap();
    registDefaultMouseMap();
    transferSettings(ProfileMode::Load);
    m_bookshelfManager = new BookProgressManager(this, getFilePathOfApplicationSetting(PROGRESS_INI));

    // Qt6 has a limit on loading large images, but this is inconvenient,
    // so we will relax this limit (and in the future make it a configurable value).
    QImageReader::setAllocationLimit(1024);
}

QVApplication::~QVApplication() = default;

QString QVApplication::getApplicationFilePath(QString subFilePath)
{
    return QDir::toNativeSeparators(QString("%1/%2").arg(applicationDirPath()).arg(subFilePath));
}

#ifdef Q_OS_WIN
QString QVApplication::settingsDirectory(const QString &appDir)
{
    if (isProgramFilesDirectory(appDir, qEnvironmentVariable("ProgramFiles")))
        return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return appDir;
}

bool QVApplication::isProgramFilesDirectory(QString path, QString base)
{
    if (base.isEmpty())
        return false;
    path = QDir::cleanPath(QDir::fromNativeSeparators(path));
    base = QDir::cleanPath(QDir::fromNativeSeparators(base));
    return path.compare(base, Qt::CaseInsensitive) == 0 || path.startsWith(base + '/', Qt::CaseInsensitive);
}
#endif

QString QVApplication::getFilePathOfApplicationSetting(QString subFilePath)
{
    if (QDir::isAbsolutePath(subFilePath))
        return QDir::toNativeSeparators(subFilePath);
#ifdef Q_OS_WIN
    return QDir::toNativeSeparators(QDir(m_settingsDirectory).filePath(subFilePath));
#else
    return getUserHomeFilePath(subFilePath);
#endif
}

QString QVApplication::getUserHomeFilePath(QString subFilePath)
{
    return QDir::toNativeSeparators(QString("%1/%2").arg(QString(qgetenv("HOME"))).arg(subFilePath));
}

QString QVApplication::getTranslationPath()
{
    const auto local = getApplicationFilePath("translations");
    if (QFileInfo::exists(QDir(local).filePath("languages.ini")))
        return local;
    return QLibraryInfo::path(QLibraryInfo::TranslationsPath);
}

QString QVApplication::CatalogDatabasePath()
{
    if (!m_catalogDatabasePath.isEmpty())
        return getFilePathOfApplicationSetting(m_catalogDatabasePath);
#ifdef Q_OS_WIN
    return getFilePathOfApplicationSetting(m_settingsDirectory == applicationDirPath() ? "database/" QV_THUMBNAILS : QV_THUMBNAILS);
#else
    return getFilePathOfApplicationSetting(QV_DATADIR "/" QV_THUMBNAILS);
#endif
}

void QVApplication::myInstallTranslator()
{
    m_languageSelector.resetTranslator(UiLanguage());
    // It is "" when it is started for the first time,
    // but it is better to set the value in order to cause unnecessary processing
    if(m_uiLanguage.isEmpty())
        setUiLanguage(m_languageSelector.language());
}

void QVApplication::registDefaultKeyMap()
{
    // Default key configs
    m_keyActions.addDefaultKey("actionExitApplicationOrFullscreen", QKeySequence("Esc"));
    m_keyActions.addDefaultKey("actionNextPage", QKeySequence("L, Right, Space"));
    m_keyActions.addDefaultKey("actionPrevPage", QKeySequence("H, Left, Backspace"));
    m_keyActions.addDefaultKey("actionFastForward", QKeySequence("Shift+L, Num+3"));
    m_keyActions.addDefaultKey("actionFastBackward", QKeySequence("Shift+H, Num+1"));
    m_keyActions.addDefaultKey("actionLastPage", QKeySequence("Ctrl+L, End"));
    m_keyActions.addDefaultKey("actionFirstPage", QKeySequence("Ctrl+H, Home"));
    m_keyActions.addDefaultKey("actionNextVolume", QKeySequence("Ctrl+J, PgDown, X"));
    m_keyActions.addDefaultKey("actionPrevVolume", QKeySequence("Ctrl+K, PgUp, Z"));
    m_keyActions.addDefaultKey("actionZoomIn", QKeySequence("K, Num++"));
    m_keyActions.addDefaultKey("actionZoomOut", QKeySequence("J, Num+-"));
    m_keyActions.addDefaultKey("actionRenameImageFile", QKeySequence("F2"));
    m_keyActions.addDefaultKey("actionShowFolder", QKeySequence("F4"));
    m_keyActions.addDefaultKey("actionShowCatalog", QKeySequence("Ctrl+/, F6"));
    m_keyActions.addDefaultKey("actionSlideShow", QKeySequence("F7"));
    m_keyActions.addDefaultKey("actionStayOnTop", QKeySequence("F8"));
    m_keyActions.addDefaultKey("actionShowMenuBar", QKeySequence("F9"));
    m_keyActions.addDefaultKey("actionDualView", QKeySequence("Y, F10"));
    m_keyActions.addDefaultKey("actionFullscreen", QKeySequence("F11"));
    m_keyActions.addDefaultKey("actionFitting", QKeySequence("M, F12, Num+*"));
    m_keyActions.addDefaultKey("actionRotate", QKeySequence("R"));
    m_keyActions.addDefaultKey("actionRecyclePage", QKeySequence("Del"));
    m_keyActions.addDefaultKey("actionDeletePage", QKeySequence("Shift+Del"));
    m_keyActions.addDefaultKey("actionCopyPage", QKeySequence("Ctrl+C"));
    m_keyActions.addDefaultKey("actionCopyFile", QKeySequence("Ctrl+Shift+C"));
    m_keyActions.addDefaultKey("actionLoadBookmark", QKeySequence("Q"));
    m_keyActions.addDefaultKey("actionSaveBookmark", QKeySequence("W"));
    m_keyActions.addDefaultKey("actionMaximizeOrNormal", QKeySequence("Return, Num+Enter"));
}

void QVApplication::registDefaultMouseMap()
{
    // Default mouse configs
    m_mouseActions.addDefaultKey("actionNextPage", QMouseSequence("+::WheelDown, +::ForwardButton"));
    m_mouseActions.addDefaultKey("actionPrevPage", QMouseSequence("+::WheelUp, +::BackButton"));
    m_mouseActions.addDefaultKey("actionContextMenu", QMouseSequence("+::RightButton"));
    m_mouseActions.addDefaultKey("actionFitting", QMouseSequence("+::RightButton+MiddleButton, Ctrl+::MiddleButton"));
    m_mouseActions.addDefaultKey("actionZoomIn", QMouseSequence("+::RightButton+WheelUp, Ctrl+::WheelUp"));
    m_mouseActions.addDefaultKey("actionZoomOut", QMouseSequence("+::RightButton+WheelDown, Ctrl+::WheelDown"));
    m_mouseActions.addDefaultKey("actionFullscreen", QMouseSequence("+::MiddleButton"));
}

void QVApplication::registActions(Ui::MainWindow *ui)
{
    // File
    QString groupName = tr("File", "File Action Group");
    m_keyActions.registAction("actionOpenFolder", ui->actionOpenFolder, groupName);
    m_keyActions.registAction("actionClearHistory", ui->actionClearHistory, groupName);
    m_keyActions.registAction("actionAutoLoaded", ui->actionAutoLoaded, groupName);
    m_keyActions.registAction("actionExit", ui->actionExit, groupName);


    // Bookmark
    groupName = tr("Bookmark", "Bookmark Action Group");
    m_keyActions.registAction("actionClearBookmarks", ui->actionClearBookmarks, groupName);
    m_keyActions.registAction("actionLoadBookmark", ui->actionLoadBookmark, groupName);
    m_keyActions.registAction("actionSaveBookmark", ui->actionSaveBookmark, groupName);

    // Navigation
    groupName = tr("Navigation", "Navigation Action Group");
    m_keyActions.registAction("actionNextPage", ui->actionNextPage, groupName);
    m_keyActions.registAction("actionPrevPage", ui->actionPrevPage, groupName);
    m_keyActions.registAction("actionNextPageOrVolume", ui->actionNextPageOrVolume, groupName);
    m_keyActions.registAction("actionPrevPageOrVolume", ui->actionPrevPageOrVolume, groupName);
    m_keyActions.registAction("actionTurnPageOnLeft", ui->actionTurnPageOnLeft, groupName);
    m_keyActions.registAction("actionTurnPageOnRight", ui->actionTurnPageOnRight, groupName);
    m_keyActions.registAction("actionFastForward", ui->actionFastForward, groupName);
    m_keyActions.registAction("actionFastBackward", ui->actionFastBackward, groupName);
    m_keyActions.registAction("actionLastPage", ui->actionLastPage, groupName);
    m_keyActions.registAction("actionFirstPage", ui->actionFirstPage, groupName);
    m_keyActions.registAction("actionNextVolume", ui->actionNextVolume, groupName);
    m_keyActions.registAction("actionPrevVolume", ui->actionPrevVolume, groupName);
    m_keyActions.registAction("actionNextOnePage", ui->actionNextOnePage, groupName);
    m_keyActions.registAction("actionPrevOnePage", ui->actionPrevOnePage, groupName);
    m_keyActions.registAction("actionSlideShow", ui->actionSlideShow, groupName);

    // Folder
    groupName = tr("Folder", "Folder Action Group");
    m_keyActions.registAction("actionShowFolder", ui->actionShowFolder, groupName);
    m_keyActions.registAction("actionShowSubfolders", ui->actionShowSubfolders, groupName);

    // Catalog
    groupName = tr("Catalog", "Catalog Action Group");
    m_keyActions.registAction("actionShowCatalog", ui->actionShowCatalog, groupName);
    m_keyActions.registAction("actionSearchTitleWithOptions", ui->actionSearchTitleWithOptions, groupName);
    m_keyActions.registAction("actionCatalogTitleWithoutOptions", ui->actionCatalogTitleWithoutOptions, groupName);
    m_keyActions.registAction("actionCatalogIconLongText", ui->actionCatalogIconLongText, groupName);

    // Image
    groupName = tr("Image", "Image Action Group");
    m_keyActions.registAction("actionRotate", ui->actionRotate, groupName);
    m_keyActions.registAction("actionFitting", ui->actionFitting, groupName);
    m_keyActions.registAction("actionFitToWindow", ui->actionFitToWindow, groupName);
    m_keyActions.registAction("actionFitToWidth", ui->actionFitToWidth, groupName);
    m_keyActions.registAction("actionZoomIn", ui->actionZoomIn, groupName);
    m_keyActions.registAction("actionZoomOut", ui->actionZoomOut, groupName);
    m_keyActions.registAction("actionDontEnlargeSmallImagesOnFitting", ui->actionDontEnlargeSmallImagesOnFitting, groupName);
    m_keyActions.registAction("actionScrollWithCursorWhenZooming", ui->actionScrollWithCursorWhenZooming, groupName);
    m_keyActions.registAction("actionLoupeTool", ui->actionLoupeTool, groupName);

    groupName = tr("Dual View", "Dual View Action Group");
    m_keyActions.registAction("actionDualView", ui->actionDualView, groupName);
    m_keyActions.registAction("actionRightSideBook", ui->actionRightSideBook, groupName);
    m_keyActions.registAction("actionWideImageAsOneView", ui->actionWideImageAsOneView, groupName);
    m_keyActions.registAction("actionFirstImageAsOneView", ui->actionFirstImageAsOneView, groupName);
    m_keyActions.registAction("actionSeparatePagesWhenWideImage", ui->actionSeparatePagesWhenWideImage, groupName);

    // View
    groupName = tr("View", "View Action Group");
    m_keyActions.registAction("actionLargeToolbarIcons", ui->actionLargeToolbarIcons, groupName);
    m_keyActions.registAction("actionShowToolBar", ui->actionShowToolBar, groupName);
    m_keyActions.registAction("actionShowStatusBar", ui->actionShowStatusBar, groupName);
    m_keyActions.registAction("actionShowPageBar", ui->actionShowPageBar, groupName);
    m_keyActions.registAction("actionShowMenuBar", ui->actionShowMenuBar, groupName);
    m_keyActions.registAction("actionShowFullscreenSignage", ui->actionShowFullscreenSignage, groupName);
    m_keyActions.registAction("actionRestoreWindowState", ui->actionRestoreWindowState, groupName);
    m_keyActions.registAction("actionFullscreen", ui->actionFullscreen, groupName);
    m_keyActions.registAction("actionExitApplicationOrFullscreen", ui->actionExitApplicationOrFullscreen, groupName);
    m_keyActions.registAction("actionMaximizeOrNormal", ui->actionMaximizeOrNormal, groupName);
    m_keyActions.registAction("actionShowPanelSeparateWindow", ui->actionShowPanelSeparateWindow, groupName);
    m_keyActions.registAction("actionStayOnTop", ui->actionStayOnTop, groupName);
    m_keyActions.registAction("actionHideMouseCursorInFullscreen", ui->actionHideMouseCursorInFullscreen, groupName);
    m_keyActions.registAction("actionSortByFileName", ui->actionSortByFileName, groupName);
    m_keyActions.registAction("actionSortByFileNameDescending", ui->actionSortByFileNameDescending, groupName);
    m_keyActions.registAction("actionSortByFileSize", ui->actionSortByFileSize, groupName);
    m_keyActions.registAction("actionSortByFileSizeDescending", ui->actionSortByFileSizeDescending, groupName);
    m_keyActions.registAction("actionSortByModifiedTime", ui->actionSortByModifiedTime, groupName);
    m_keyActions.registAction("actionSortByModifiedTimeDescending", ui->actionSortByModifiedTimeDescending, groupName);

    // ContextMenu
    groupName = tr("ContextMenu", "ContextMenu Action Group");
    m_keyActions.registAction("actionContextMenu", ui->actionContextMenu, groupName);
    m_keyActions.registAction("actionOpenFiler", ui->actionOpenFiler, groupName);
    m_keyActions.registAction("actionOpenExif", ui->actionOpenExif, groupName);
    m_keyActions.registAction("actionCopyPage", ui->actionCopyPage, groupName);
    m_keyActions.registAction("actionCopyFile", ui->actionCopyFile, groupName);
    m_keyActions.registAction("actionRecyclePage", ui->actionRecyclePage, groupName);
    m_keyActions.registAction("actionDeletePage", ui->actionDeletePage, groupName);
    m_keyActions.registAction("actionMailAttachment", ui->actionMailAttachment, groupName);
    m_keyActions.registAction("actionRenameImageFile", ui->actionRenameImageFile, groupName);
    m_keyActions.registAction("actionShowToolBar", ui->actionShowToolBar, groupName);
    m_keyActions.registAction("actionShowToolBar", ui->actionShowToolBar, groupName);
    m_keyActions.registAction("actionShowToolBar", ui->actionShowToolBar, groupName);

    // Shader
    groupName = tr("Shader", "Shader Action Group");
    m_keyActions.registAction("actionShaderBilinear", ui->actionShaderBilinear, groupName);
#ifndef QV_WITHOUT_OPENGL
    m_keyActions.registAction("actionShaderBicubic", ui->actionShaderBicubic, groupName);
    m_keyActions.registAction("actionShaderLanczos", ui->actionShaderLanczos, groupName);
#endif
//    m_keyActions.registAction("actionShaderBilinearBeforeCpuBicubic", ui->actionShaderBilinearBeforeCpuBicubic, groupName);
    m_keyActions.registAction("actionShaderCpuBicubic", ui->actionShaderCpuBicubic, groupName);
    m_keyActions.registAction("actionShaderCpuSpline16", ui->actionShaderCpuSpline16, groupName);
    m_keyActions.registAction("actionShaderCpuSpline36", ui->actionShaderCpuSpline36, groupName);
    m_keyActions.registAction("actionShaderCpuLanczos3", ui->actionShaderCpuLanczos3, groupName);
    m_keyActions.registAction("actionShaderCpuLanczos4", ui->actionShaderCpuLanczos4, groupName);
    m_keyActions.registAction("actionShaderNearestNeighbor", ui->actionShaderNearestNeighbor, groupName);

    // Help
    groupName = tr("Help", "Help Action Group");
    m_keyActions.registAction("actionOpenKeyConfig", ui->actionOpenKeyConfig, groupName);
    m_keyActions.registAction("actionOpenMouseConfig", ui->actionOpenMouseConfig, groupName);
    m_keyActions.registAction("actionOpenOptionsDialog", ui->actionOpenOptionsDialog, groupName);
    m_keyActions.registAction("actionProjectWeb", ui->actionProjectWeb, groupName);
    m_keyActions.registAction("actionCheckVersion", ui->actionCheckVersion, groupName);
    m_keyActions.registAction("actionAppVersion", ui->actionAppVersion, groupName);

    m_mouseActions.actions() = m_keyActions.actions();
    m_mouseActions.nameByGroups() = m_keyActions.nameByGroups();
}

void QVApplication::addHistory(QString path)
{
    const QString unixpath = QDir::fromNativeSeparators(path);
    if(m_history.contains(unixpath)) {
        m_history.removeOne(unixpath);
    }
    m_history.push_front(unixpath);
    while(m_history.size() > m_maxHistoryCount)
        m_history.pop_back();
}

void QVApplication::addBookMark(QString path, bool canDumplication)
{
    const QString unixpath = QDir::fromNativeSeparators(path);
    if(canDumplication) {
        m_bookmarks.push_front(unixpath);
        return;
    }
    if(m_bookmarks.contains(unixpath)) {
        m_bookmarks.removeOne(unixpath);
    }
    m_bookmarks.push_front(unixpath);
    while(m_bookmarks.size() > m_maxBookmarkCount)
        m_bookmarks.pop_back();
}


void QVApplication::setUiTheme(QString name)
{
    QFile file(":/themes/" + name + ".qss");
    if (!file.open(QFile::ReadOnly)) {
        name = "Default";
        file.setFileName(":/themes/Default.qss");
        if (!file.open(QFile::ReadOnly))
            return;
    }
    m_uiTheme = name;
    setStyleSheet(QString::fromUtf8(file.readAll()));
}

void QVApplication::saveSettings()
{
    transferSettings(ProfileMode::Save);
    if (SaveReadProgress())
        m_bookshelfManager->save();
}
