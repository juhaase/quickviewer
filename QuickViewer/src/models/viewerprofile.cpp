#include "qvapplication.h"
#include <type_traits>

namespace {
QString defaultPictureFolder()
{
#ifdef Q_OS_WIN
    const auto path = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return path.isEmpty() ? QStringLiteral("./") : QDir::toNativeSeparators(path);
#else
    return QStringLiteral("~/");
#endif
}
}

void QVApplication::transferSettings(ProfileMode mode)
{
    QSettings profile(getFilePathOfApplicationSetting(APP_INI), QSettings::IniFormat);
    const bool load = mode == ProfileMode::Load;

    // One entry per persisted preference. Keep enum names and hexadecimal
    // colors compatible with existing INI files, including legacy key spellings.
    auto field = [&](const QString &key, auto &value, const QVariant &fallback) {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_enum_v<T>) {
            const auto meta = QMetaEnum::fromType<T>();
            if (load)
                value = static_cast<T>(meta.keysToValue(profile.value(key, fallback).toString().toLatin1()));
            else
                profile.setValue(key, QString::fromLatin1(meta.valueToKey(value)));
        } else if constexpr (std::is_same_v<T, QColor>) {
            if (load)
                value = QColor(profile.value(key, fallback).toString().toUInt(nullptr, 16));
            else
                profile.setValue(key, QString::number(value.rgb(), 16));
        } else if (load) {
            value = profile.value(key, fallback).value<T>();
        } else {
            profile.setValue(key, QVariant::fromValue(value));
        }
    };

    field("View/ImageSortBy", m_imageSortBy, "SortByFileName");
    field("View/Fitting", m_fitting, true);
    field("View/ImageFitMode", m_fitMode, "FitToRect");
    field("View/DualView", m_dualView, false);
    field("View/StayOnTop", m_stayOnTop, false);
    field("View/RightSideBook", m_rightSideBook, QLocale::system().language() == QLocale::Japanese);
    field("View/WideImageAsOnePageInDualView", m_wideImageAsOnePageInDualView, true);
    field("View/FirstImageAsOnePageInDualView", m_firstImageAsOnePageInDualView, false);
    field("View/SeparatePagesWhenWideImage", m_separatePagesWhenWideImage, false);
    field("View/ShowToolBar", m_showToolBar, true);
    field("View/ShowSliderBar", m_showSliderBar, true);
    field("View/ShowStatusBar", m_showStatusBar, true);
    field("View/ShowMenuBar", m_showMenuBar, true);
    field("View/ShowSubfolders", m_showSubfolders, false);
    field("View/SlideShowWait", m_slideShowWait, 5000);

    const int width = load ? primaryScreen()->geometry().width() : 0;
#ifdef Q_PROCESSOR_X86_64
    constexpr int defaultVolumes = 5, defaultImages = 22;
#else
    constexpr int defaultVolumes = 1, defaultImages = 6;
#endif
    field("View/MaxTextureSize", m_maxTextureSize, width < 2048 ? 4096 : int(width * 2.1));
    field("View/MaxVolumesCache", m_maxVolumesCache, defaultVolumes);
    field("View/MaxImagesCache", m_maxImagesCache, defaultImages);
    if (load) {
        // Match the options dialog's minimums for manually edited settings.
        m_maxTextureSize = qMax(1024, m_maxTextureSize);
        m_maxVolumesCache = qMax(1, m_maxVolumesCache);
        m_maxImagesCache = qMax(4, m_maxImagesCache);
    }

    field("View/BackgroundColor", m_backgroundColor, "0x797979");
    field("View/BackgroundColor2", m_backgroundColor2, "0x5e5e5e");
    field("View/UseCheckeredPattern", m_useCheckeredPattern, true);
    field("View/DontEnlargeSmallImagesOnFitting", m_dontEnlargeSmallImagesOnFitting, true);
    field("View/ShowFullscreenSignage", m_showFullscreenSignage, false);
    field("View/DontShrinkForLargeImage", m_dontShrinkForLargeImage, false);
    field(direct2DKey, m_useDirect2D, false);
    field("View/UseFastDCTForJPEG", m_useFastDCTForJPEG, true);
    field("View/HowToLoadSVG", m_howToLoadSVG, "imageformat");
    if (load)
        setHowToLoadSVG(m_howToLoadSVG);
    field("View/ShowPanelSeparateWindow", m_showPanelSeparateWindow, false);
    field("View/LargeToolbarIcons", m_largeToolbarIcons, false);
    field("View/HideMenuBarParmanently", m_hideMenuBarParmanently, false);
    field("View/HideToolBarParmanently", m_hideToolBarParmanently, false);
    field("View/HidePageBarParmanently", m_hidePageBarParmanently, false);
    field("View/HideMenuBarInFullscreen", m_hideMenuBarInFullscreen, false);
    field("View/HideToolBarInFullscreen", m_hideToolBarInFullscreen, false);
    field("View/HidePageBarInFullscreen", m_hidePageBarInFullscreen, false);
    field("View/HideScrollBarInFullscreen", m_hideScrollBarInFullscreen, true);
    field("View/HideMouseCursorInFullscreen", m_hideMouseCursorInFullscreen, false);
    field("View/TitleTextFormat", m_titleTextFormat, QV_WINDOWTITLE_FORMAT);
    field("View/StatusTextFormat", m_statusTextFormat, QV_STATUSBAR_FORMAT);
    field("View/TopWindowWhenRunWithAssoc", m_topWindowWhenRunWithAssoc, true);
    field("View/TopWindowWhenDropped", m_topWindowWhenDropped, true);
    field("View/LoupeTool", m_loupeTool, false);
    field("View/ScrollWithCursorWhenZooming", m_scrollWithCursorWhenZooming, true);
    field("View/ShowOptionViewOnStartup", m_showOptionViewOnStartup, "FolderStartup");
    field("View/SlideShowOnNormalWindow", m_slideShowOnNormalWindow, true);
    field("View/SlideshowRandomly", m_slideShowRandomly, false);

    field("WindowState/RestoreWindowState", m_restoreWindowState, false);
    field("WindowState/WindowGeometry", m_windowGeometry, QByteArray());
    field("WindowState/WindowState", m_windowState, QByteArray());
    field("WindowState/BeginAsFullscreen", m_beginAsFullscreen, false);
    field("File/AutoLoaded", m_autoLoaded, false);
    field("File/History", m_history, QStringList());
    field("File/MaxHistoryCount", m_maxHistoryCount, 36);
    field("File/Bookmarks", m_bookmarks, QStringList());
    field("File/MaxBookmarkCount", m_maxBookmarkCount, 20);
    field("File/ProhibitMultipleRunning", m_prohibitMultipleRunning, false);
    field("File/LastViewPath", m_lastViewPath, "");
    field("File/DontSavingHistory", m_dontSavingHistory, false);
    field("File/ExtractSolidArchiveToTemporaryDir", m_extractSolidArchiveToTemporaryDir, true);
    field("File/LastOpenedFolderPath", m_lastOpenedFolderPath, "");

    field("Folder/HomeFolderPath", m_homeFolderPath, load ? defaultPictureFolder() : QString());
    field("Folder/FolderSortMode", m_folderSortMode, "OrderByName");
    field("Folder/OpenVolumeWithProgress", m_openVolumeWithProgress, true);
    field("Folder/ShowReadProgress", m_showReadProgress, true);
    field("Folder/SaveReadProgress", m_saveReadProgress, true);
    field("Folder/SaveFolderViewWidth", m_saveFolderViewWidth, false);
    field("Folder/FolderViewWidth", m_folderViewWidth, 200);

    field("Catalog/CatalogViewModeSetting", m_catalogViewModeSetting, "Icon");
    // Only explicit choices persist. Portable and roaming defaults differ.
    if (!load && m_catalogDatabasePath.isEmpty())
        profile.remove("Catalog/CatalogDatabasePath");
    else
        field("Catalog/CatalogDatabasePath", m_catalogDatabasePath, QString());
    field("Catalog/MaxSearchByCharChanged", m_maxSearchByCharChanged, 10000);
    field("Catalog/MaxShowFrontpage", m_maxShowFrontpage, 1000);
    field("Catalog/TitleWithoutOptions", m_titleWithoutOptions, false);
    field("Catalog/SearchTitleWithOptions", m_searchTitleWithOptions, false);
    field("Catalog/ShowTagBar", m_showTagBar, true);
    field("Catalog/IconLongText", m_iconLongText, false);
    field("Catalog/SaveCatalogViewWidth", m_saveCatalogViewWidth, false);
    field("Catalog/CatalogViewWidth", m_catalogViewWidth, 200);

    auto bindings = [&](const QString &group, auto &actions) {
        profile.beginGroup(group);
        const auto &map = actions.keyMaps();
        if (load) {
            using Sequence = typename std::decay_t<decltype(map)>::mapped_type;
            const auto keys = profile.childKeys();
            for (const auto &name : keys)
                actions.updateKey(name, Sequence(profile.value(name).toString()), true);
        } else {
            for (auto it = map.cbegin(); it != map.cend(); ++it)
                profile.setValue(it.key(), it.value().toString());
        }
        profile.endGroup();
    };
    bindings("KeyConfig", m_keyActions);
    bindings("MouseConfig", m_mouseActions);

    field("Shader/Effect", m_effect, "Bilinear");
    field("Shader/BicubicShaderPath", m_bicubicShaderPath, "shaders/bicubic.frag");
    field("Shader/LanczosShaderPath", m_lanczosShaderPath, "shaders/lanczos.frag");
    field("Others/UiLanguage", m_uiLanguage, "");
    auto forceText = m_languageSelector.ForceUseText();
    field("Others/ForceUseText", forceText, forceText);
    field("Others/ConfirmDeletePage", m_confirmDeletePage, true);
    field("Appearance/UiTheme", m_uiTheme, "Default");
    if (load) {
        m_languageSelector.setForceUseText(forceText);
        setUiTheme(m_uiTheme);
    } else {
        profile.sync();
    }
}
