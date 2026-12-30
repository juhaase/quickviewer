#include "viewerprofile.h"

#include <type_traits>

void RecentPaths::remember(const QString &path)
{
    const auto normalized = QDir::fromNativeSeparators(path);
    items.removeAll(normalized);
    items.prepend(normalized);
    if (items.size() > limit)
        items.resize(qMax(0, limit));
}

namespace {
constexpr char catalogPath[] = "Catalog/CatalogDatabasePath";

QString defaultPictureFolder()
{
#ifdef Q_OS_WIN
    const auto path = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return path.isEmpty() ? QStringLiteral("./") : QDir::toNativeSeparators(path);
#else
    return QStringLiteral("~/");
#endif
}

// Preserve the established INI keys, including legacy spellings.
// Both directions use the same mapping. Missing values retain typed defaults.
void visitFields(auto &p, auto field)
{
    field("View/ImageSortBy", p.files.order);
    field("View/Fitting", p.view.fitting);
    field("View/ZoomOnChange", p.view.zoomOnChange);
    field("View/LoopFolder", p.view.loopFolder);
    field("View/ShuffleFolder", p.view.shuffleFolder);
    field("View/ImageFitMode", p.view.fitMode);
    field("View/DualView", p.view.dual);
    field("View/StayOnTop", p.window.stayOnTop);
    field("View/RightSideBook", p.view.rightToLeft);
    field("View/WideImageAsOnePageInDualView", p.view.wideAlone);
    field("View/FirstImageAsOnePageInDualView", p.view.coverAlone);
    field("View/SeparatePagesWhenWideImage", p.view.splitWide);
    field("View/ShowToolBar", p.window.showToolBar);
    field("View/ShowSliderBar", p.window.showPageBar);
    field("View/ShowStatusBar", p.window.showStatusBar);
    field("View/ShowMenuBar", p.window.showMenuBar);
    field("View/ShowSubfolders", p.files.recursive);
    field("View/SlideShowWait", p.slideshow.intervalMs);
    field("View/MaxTextureSize", p.decode.textureLimit);
    field("View/MaxVolumesCache", p.cache.volumes);
    field("View/MaxImagesCache", p.cache.images);
    field("View/BackgroundColor", p.view.background);
    field("View/BackgroundColor2", p.view.alternateBackground);
    field("View/UseCheckeredPattern", p.view.checkered);
    field("View/DontEnlargeSmallImagesOnFitting", p.view.dontEnlargeSmall);
    field("View/ShowFullscreenSignage", p.window.fullscreenSignage);
    field("View/DontShrinkForLargeImage", p.decode.dontShrink);
    field(ViewerProfile::direct2DKey, p.ui.direct2D);
    field("View/UseFastDCTForJPEG", p.decode.fastDct);
    field("View/HowToLoadSVG", p.decode.svg);
    field("View/ShowPanelSeparateWindow", p.window.separatePanels);
    field("View/LargeToolbarIcons", p.window.largeToolbarIcons);
    field("View/HideMenuBarParmanently", p.window.hideMenuBarPermanently);
    field("View/HideToolBarParmanently", p.window.hideToolBarPermanently);
    field("View/HidePageBarParmanently", p.window.hidePageBarPermanently);
    field("View/HideMenuBarInFullscreen", p.window.hideMenuBarInFullscreen);
    field("View/HideToolBarInFullscreen", p.window.hideToolBarInFullscreen);
    field("View/HidePageBarInFullscreen", p.window.hidePageBarInFullscreen);
    field("View/HideScrollBarInFullscreen", p.window.hideScrollBarInFullscreen);
    field("View/HideWindowScrollBars", p.window.hideWindowScrollBars);
    field("View/HideFolderFullscreen", p.window.hideFolderFullscreen);
    field("View/HideMouseCursorInFullscreen", p.window.hideMouseCursorInFullscreen);
    field("View/TitleTextFormat", p.window.titleFormat);
    field("View/StatusTextFormat", p.window.statusFormat);
    field("View/TopWindowWhenRunWithAssoc", p.window.raiseOnOpen);
    field("View/TopWindowWhenDropped", p.window.raiseOnDrop);
    field("View/LoupeTool", p.view.loupe);
    field("View/ScrollWithCursorWhenZooming", p.view.scrollWithCursor);
    field("View/ShowOptionViewOnStartup", p.window.startupPanel);
    field("View/SlideShowOnNormalWindow", p.slideshow.windowed);
    field("View/SlideshowRandomly", p.slideshow.random);

    field("WindowState/RestoreWindowState", p.window.restore);
    field("WindowState/WindowGeometry", p.window.geometry);
    field("WindowState/WindowState", p.window.state);
    field("WindowState/BeginAsFullscreen", p.window.startFullscreen);

    field("File/AutoLoaded", p.files.reopenLast);
    field("File/History", p.history.items);
    field("File/MaxHistoryCount", p.history.limit);
    field("File/Bookmarks", p.bookmarks.items);
    field("File/MaxBookmarkCount", p.bookmarks.limit);
    field("File/ProhibitMultipleRunning", p.ui.singleInstance);
    field("File/LastViewPath", p.files.lastPath);
    field("File/DontSavingHistory", p.files.disableHistory);
    field("File/ExtractSolidArchiveToTemporaryDir", p.files.extractSolid);
    field("File/LastOpenedFolderPath", p.files.lastFolder);
    field("File/Destinations", p.files.destinations);

    field("Comparison/LeftFolder", p.comparison.left);
    field("Comparison/RightFolder", p.comparison.right);
    field("Comparison/ShowDifference", p.comparison.difference);
    field("Comparison/DifferenceScale", p.comparison.scale);

    field("Folder/HomeFolderPath", p.folder.home);
    field("Folder/FolderSortMode", p.folder.order);
    field("Folder/OpenVolumeWithProgress", p.files.resumeReading);
    field("Folder/ShowReadProgress", p.folder.showProgress);
    field("Folder/SaveReadProgress", p.files.saveProgress);
    field("Folder/SaveFolderViewWidth", p.folder.saveWidth);
    field("Folder/FolderViewWidth", p.folder.width);

    field("Catalog/CatalogViewModeSetting", p.catalog.viewMode);
    field("Catalog/MaxSearchByCharChanged", p.catalog.maxSearchByCharChanged);
    field("Catalog/MaxShowFrontpage", p.catalog.maxShowFrontpage);
    field("Catalog/TitleWithoutOptions", p.catalog.titleWithoutOptions);
    field("Catalog/SearchTitleWithOptions", p.catalog.searchTitleWithOptions);
    field("Catalog/ShowTagBar", p.catalog.showTagBar);
    field("Catalog/IconLongText", p.catalog.iconLongText);
    field("Catalog/SaveCatalogViewWidth", p.catalog.saveWidth);
    field("Catalog/CatalogViewWidth", p.catalog.width);

    field("Shader/Effect", p.shader.effect);
    field("Shader/BeforeArea", p.shader.beforeArea);
    field("Shader/SigmoidalUpscaling", p.shader.sigmoid);
    field("Shader/BackgroundScaling", p.shader.backgroundScaling);
    field("Shader/BicubicShaderPath", p.shader.bicubicPath);
    field("Shader/LanczosShaderPath", p.shader.lanczosPath);

    field("Others/UiLanguage", p.ui.language);
    field("Others/ConfirmDeletePage", p.files.confirmDelete);

    field("Appearance/UiTheme", p.ui.theme);
}
}

ViewerProfile ViewerProfile::read(const QSettings &settings, int screenWidth)
{
    ViewerProfile result;
    result.folder.home = defaultPictureFolder();
    if (screenWidth >= 2048)
        result.decode.textureLimit = int(screenWidth * 2.1);
    result.catalog.databasePath = settings.value(catalogPath).toString();

    visitFields(result, [&]<typename T>(const QString &key, T &value) {
        const auto stored = settings.value(key);
        if (!stored.isValid())
            return;
        if constexpr (std::is_enum_v<T>) {
            auto name = stored.toByteArray();
            if constexpr (std::is_same_v<T, qvEnums::ShaderEffect>) {
                if (name == "CpuLanczos4")
                    name = "CpuLanczos3";
            }
            bool valid = false;
            const auto code = QMetaEnum::fromType<T>().keyToValue(name, &valid);
            if (valid)
                value = static_cast<T>(code);
        } else if constexpr (std::is_same_v<T, QColor>) {
            bool valid = false;
            const auto rgb = stored.toString().toUInt(&valid, 16);
            if (valid)
                value = QColor(rgb);
        } else {
            value = stored.value<T>();
        }
    });
    result.decode.setSvg(result.decode.svg);
    result.decode.textureLimit = qMax(1024, result.decode.textureLimit);
    result.cache.volumes = qMax(1, result.cache.volumes);
    result.cache.images = qMax(4, result.cache.images);
    result.history.limit = qMax(0, result.history.limit);
    result.bookmarks.limit = qMax(0, result.bookmarks.limit);
    return result;
}

void ViewerProfile::write(QSettings &settings) const
{
    // Only explicit choices persist. Portable and roaming defaults differ.
    if (catalog.databasePath.isEmpty())
        settings.remove(catalogPath);
    else
        settings.setValue(catalogPath, catalog.databasePath);

    visitFields(*this, [&]<typename T>(const QString &key, const T &value) {
        if constexpr (std::is_enum_v<T>)
            settings.setValue(key, QString::fromLatin1(QMetaEnum::fromType<T>().valueToKey(
                static_cast<std::underlying_type_t<T>>(value))));
        else if constexpr (std::is_same_v<T, QColor>)
            settings.setValue(key, QString::number(value.rgb(), 16));
        else
            settings.setValue(key, QVariant::fromValue(value));
    });
}
