#pragma once

#include <QColor>
#include "qv_init.h"

// The only shader settings needed by raster workers.
struct RasterFilter
{
    qvEnums::ShaderEffect effect = qvEnums::Bilinear;
    bool sigmoid = true;
};

struct RecentPaths
{
    int limit;
    QStringList items;

    void remember(const QString &path);
};

// Owned by the application on the UI thread. Workers receive only the
// inputs they need, copied at the point where work is scheduled.
struct ViewerProfile
{
    static constexpr char direct2DKey[] = "View/UseDirect2D";
    static ViewerProfile read(const QSettings &settings, int screenWidth);
    void write(QSettings &settings) const;

    struct View {
        bool fitting = true;
        qvEnums::ZoomOnChange zoomOnChange = qvEnums::KeepZoom;
        bool loopFolder = false;
        bool shuffleFolder = false;
        qvEnums::FitMode fitMode = qvEnums::FitToRect;
        bool dual = false;
        bool rightToLeft = QLocale::system().language() == QLocale::Japanese;
        bool wideAlone = true;
        bool coverAlone = false;
        bool splitWide = false;
        bool dontEnlargeSmall = true;
        bool loupe = false;
        bool scrollWithCursor = true;
        QColor background{0x797979};
        QColor alternateBackground{0x5e5e5e};
        bool checkered = true;
    } view;

    struct Slideshow {
        int intervalMs = 5000;
        bool windowed = true;
        bool random = false;
    } slideshow;

    struct Window {
        bool stayOnTop = false;
        bool restore = false;
        QByteArray geometry;
        QByteArray state;
        bool startFullscreen = false;
        bool separatePanels = false;
        qvEnums::OptionViewOnStartup startupPanel = qvEnums::FolderStartup;
        bool raiseOnOpen = true;
        bool raiseOnDrop = true;
        bool fullscreenSignage = false;
        bool hideMenuBarInFullscreen = false;
        bool hideToolBarInFullscreen = false;
        bool hidePageBarInFullscreen = false;
        bool hideScrollBarInFullscreen = true;
        bool hideWindowScrollBars = false;
        bool hideFolderFullscreen = false;
        bool hideMouseCursorInFullscreen = false;
        bool hideMenuBarPermanently = false;
        bool hideToolBarPermanently = false;
        bool hidePageBarPermanently = false;
        bool showToolBar = true;
        bool showMenuBar = true;
        bool showPageBar = true;
        bool showStatusBar = true;
        bool largeToolbarIcons = false;
        QString titleFormat = QStringLiteral(QV_WINDOWTITLE_FORMAT);
        QString statusFormat = QStringLiteral(QV_STATUSBAR_FORMAT);
    } window;

    struct Cache {
#ifdef Q_PROCESSOR_X86_64
        int volumes = 5;
        int images = 22;
#else
        int volumes = 1;
        int images = 6;
#endif
    } cache;

    struct Decode {
        int textureLimit = 4096;
        bool dontShrink = false;
        bool fastDct = true;
        QString svg = QStringLiteral("imageformat");

        bool operator==(const Decode &) const = default;
        void setSvg(const QString &method)
        {
            svg = method == "qsvg" ? QStringLiteral("qtsvg") : method;
        }
    } decode;

    struct Shader : RasterFilter {
        qvEnums::ShaderEffect beforeArea = qvEnums::Bilinear;
        bool backgroundScaling = true;
        QString bicubicPath = QStringLiteral("shaders/bicubic.frag");
        QString lanczosPath = QStringLiteral("shaders/lanczos.frag");
    } shader;

    struct Files {
        qvEnums::ImageSortBy order = qvEnums::SortByFileName;
        bool recursive = false;
        bool extractSolid = true;
        bool reopenLast = false;
        QString lastPath;
        QString lastFolder;
        QStringList destinations;
        bool disableHistory = false;
        bool resumeReading = true;
        bool saveProgress = true;
        bool confirmDelete = true;
    } files;

    struct Comparison {
        QString left;
        QString right;
        bool difference = false;
        qvEnums::DifferenceScale scale = qvEnums::DifferenceScale::Direct;
    } comparison;

    RecentPaths history{36, {}};
    RecentPaths bookmarks{20, {}};

    struct Folder {
        QString home;
        qvEnums::FolderViewSort order = qvEnums::OrderByName;
        bool showProgress = true;
        bool saveWidth = false;
        int width = 200;
    } folder;

    struct Catalog {
        qvEnums::CatalogViewMode viewMode = qvEnums::Icon;
        QString databasePath;
        int maxSearchByCharChanged = 10000;
        int maxShowFrontpage = 1000;
        bool titleWithoutOptions = false;
        bool searchTitleWithOptions = false;
        bool showTagBar = true;
        bool iconLongText = false;
        bool saveWidth = false;
        int width = 200;
    } catalog;

    struct Interface {
        QString language;
        QString theme = QStringLiteral("Default");
        bool singleInstance = false;
        bool direct2D = false;
    } ui;
};
