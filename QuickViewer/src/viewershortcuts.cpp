#include "viewershortcuts.h"

#include "qvapplication.h"
#include "ui_mainwindow.h"

namespace {
const auto retiredLanczos = QStringLiteral("actionShaderCpuLanczos4");
const auto currentLanczos = QStringLiteral("actionShaderCpuLanczos3");
}

ViewerShortcuts::ViewerShortcuts(QString profilePath)
    : m_profilePath(std::move(profilePath))
{
    reload();
}

void ViewerShortcuts::reload()
{
    // Keep the registered window actions and their translated headings.
    keys.clear();
    mouse.clear();
    keys.addDefaultKey("actionExitApplicationOrFullscreen", QKeySequence("Esc"));
    keys.addDefaultKey("actionNextPage", QKeySequence("L, Right, Space"));
    keys.addDefaultKey("actionPrevPage", QKeySequence("H, Left, Backspace"));
    keys.addDefaultKey("actionFastForward", QKeySequence("Shift+L, Num+3"));
    keys.addDefaultKey("actionFastBackward", QKeySequence("Shift+H, Num+1"));
    keys.addDefaultKey("actionLastPage", QKeySequence("Ctrl+L, End"));
    keys.addDefaultKey("actionFirstPage", QKeySequence("Ctrl+H, Home"));
    keys.addDefaultKey("actionNextVolume", QKeySequence("Ctrl+J, PgDown, X"));
    keys.addDefaultKey("actionPrevVolume", QKeySequence("Ctrl+K, PgUp, Z"));
    keys.addDefaultKey("actionZoomIn", QKeySequence("K, Num++"));
    keys.addDefaultKey("actionZoomOut", QKeySequence("J, Num+-"));
    keys.addDefaultKey("actionRenameImageFile", QKeySequence("F2"));
    keys.addDefaultKey("actionShowFolder", QKeySequence("F4"));
    keys.addDefaultKey("actionShowCatalog", QKeySequence("Ctrl+/, F6"));
    keys.addDefaultKey("actionSlideShow", QKeySequence("F7"));
    keys.addDefaultKey("actionStayOnTop", QKeySequence("F8"));
    keys.addDefaultKey("actionShowMenuBar", QKeySequence("F9"));
    keys.addDefaultKey("actionDualView", QKeySequence("Y, F10"));
    keys.addDefaultKey("actionFullscreen", QKeySequence("F11"));
    keys.addDefaultKey("actionFitting", QKeySequence("M, F12, Num+*"));
    static constexpr struct { const char *name; Qt::Key key; } zoomKeys[] = {
        {"actionZoom100", Qt::Key_1}, {"actionZoom200", Qt::Key_2},
        {"actionZoom300", Qt::Key_3}, {"actionZoom400", Qt::Key_4},
        {"actionFitToRealSize", Qt::Key_8}, {"actionFitToWidth", Qt::Key_9},
        {"actionFitToWindow", Qt::Key_0},
    };
    for (const auto &[name, key] : zoomKeys)
        keys.addDefaultKey(name, QKeySequence(key));
    keys.addDefaultKey("actionRotate", QKeySequence("R"));
    keys.addDefaultKey("actionRecyclePage", QKeySequence("Del"));
    keys.addDefaultKey("actionDeletePage", QKeySequence("Shift+Del"));
    keys.addDefaultKey("actionCopyPage", QKeySequence("Ctrl+C"));
    QKeySequence copyPath("Ctrl+Shift+C");
    keys.addDefaultKey("actionCopyAsPath", copyPath);
    keys.addDefaultKey("actionLoadBookmark", QKeySequence("Q"));
    keys.addDefaultKey("actionSaveBookmark", QKeySequence("W"));
    keys.addDefaultKey("actionMaximizeOrNormal", QKeySequence("Return, Num+Enter"));
    mouse.addDefaultKey("actionNextPage", QMouseSequence("+::WheelDown, +::ForwardButton"));
    mouse.addDefaultKey("actionPrevPage", QMouseSequence("+::WheelUp, +::BackButton"));
    mouse.addDefaultKey("actionContextMenu", QMouseSequence("+::RightButton"));
    mouse.addDefaultKey("actionFitting", QMouseSequence("+::RightButton+MiddleButton, Ctrl+::MiddleButton"));
    mouse.addDefaultKey("actionZoomIn", QMouseSequence("+::RightButton+WheelUp, Ctrl+::WheelUp"));
    mouse.addDefaultKey("actionZoomOut", QMouseSequence("+::RightButton+WheelDown, Ctrl+::WheelDown"));
    mouse.addDefaultKey("actionFullscreen", QMouseSequence("+::MiddleButton"));

    QSettings profile(m_profilePath, QSettings::IniFormat);
    const bool oldProfile = !profile.contains("KeyConfig/actionCopyAsPath");
    auto read = [&](const QString &group, auto &actions) {
        using Sequence = typename std::decay_t<decltype(actions.keyMaps())>::mapped_type;
        profile.beginGroup(group);
        const auto names = profile.childKeys();
        // Profiles contain empty placeholders for unbound actions. Keep
        // a real Lanczos 3 binding, otherwise transfer the retired one.
        const bool migrate = names.contains(retiredLanczos) && profile.value(currentLanczos).toString().isEmpty();
        for (const auto &name : names) {
            if (name == (migrate ? currentLanczos : retiredLanczos))
                continue;
            // Older profiles saved the Copy File default as an explicit binding.
            if (oldProfile && group == "KeyConfig" && name == "actionCopyFile"
                    && QKeySequence(profile.value(name).toString()) == copyPath) {
                actions.updateKey(name, {}, true);
                continue;
            }
            const auto text = profile.value(name).toString();
            actions.updateKey(name == retiredLanczos ? currentLanczos : name,
                              text.isEmpty() ? Sequence{} : Sequence(text), true);
        }
        profile.endGroup();
    };
    read("KeyConfig", keys);
    // A user-defined shortcut on another action takes precedence.
    if (oldProfile && keys.getNameByKey(copyPath) != "actionCopyAsPath")
        keys.updateKey("actionCopyAsPath", {}, true);
    // Older versions saved empty fit placeholders. Only fill unused digits
    // once, so clearing a shortcut in the editor survives the next startup.
    if (!profile.contains("KeyConfig/actionZoom100")) {
        for (const auto &[name, key] : zoomKeys) {
            QKeySequence digit(key);
            const auto binding = keys.getKey(name);
            const auto owner = keys.getNameByKey(digit);
            if (binding.isEmpty() && owner.isEmpty())
                keys.updateKey(name, digit, true);
            else if (binding == digit && owner != name)
                keys.updateKey(name, {}, true);
        }
    }
    read("MouseConfig", mouse);
}

bool ViewerShortcuts::save()
{
    QSettings profile(m_profilePath, QSettings::IniFormat);
    if (!profile.isWritable() || profile.status() != QSettings::NoError)
        return false;
    auto write = [&](const QString &group, auto &actions) {
        profile.beginGroup(group);
        profile.remove(retiredLanczos);
        const auto &map = actions.keyMaps();
        for (auto it = map.cbegin(); it != map.cend(); ++it)
            profile.setValue(it.key(), it.value().toString());
        profile.endGroup();
    };
    write("KeyConfig", keys);
    write("MouseConfig", mouse);
    profile.sync();
    return profile.status() == QSettings::NoError;
}

void ViewerShortcuts::bind(Ui::MainWindow &ui)
{
    // Rebuild translated headings without changing the saved key or mouse maps.
    keys.nameByGroups().clear();
    // The form's object names are also the persisted shortcut IDs.
    auto group = [this](const QString &label, std::initializer_list<QAction *> actions) {
        for (auto *action : actions)
            keys.registAction(action->objectName(), action, label);
    };
    group(QVApplication::tr("File", "File Action Group"), {
        ui.actionOpenFolder, ui.actionCompareFolders, ui.actionConfigureDestinations,
        ui.actionClearHistory, ui.actionAutoLoaded, ui.actionExit,
    });
    group(QVApplication::tr("Bookmark", "Bookmark Action Group"), {
        ui.actionClearBookmarks, ui.actionLoadBookmark, ui.actionSaveBookmark,
    });
    group(QVApplication::tr("Navigation", "Navigation Action Group"), {
        ui.actionNextPage, ui.actionPrevPage, ui.actionNextPageOrVolume, ui.actionPrevPageOrVolume,
        ui.actionTurnPageOnLeft, ui.actionTurnPageOnRight, ui.actionFastForward,
        ui.actionFastBackward, ui.actionLastPage, ui.actionFirstPage, ui.actionNextVolume,
        ui.actionPrevVolume, ui.actionNextOnePage, ui.actionPrevOnePage, ui.actionSlideShow,
        ui.actionLoopFolder, ui.actionShuffleFolder,
    });
    group(QVApplication::tr("Folder", "Folder Action Group"), {
        ui.actionShowFolder, ui.actionShowSubfolders,
    });
    group(QVApplication::tr("Catalog", "Catalog Action Group"), {
        ui.actionShowCatalog, ui.actionSearchTitleWithOptions, ui.actionCatalogTitleWithoutOptions,
        ui.actionCatalogIconLongText,
    });
    group(QVApplication::tr("Image", "Image Action Group"), {
        ui.actionRotate, ui.actionFitting, ui.actionFitToWindow, ui.actionFitToWidth,
        ui.actionFitToHeight, ui.actionFitToRealSize,
        ui.actionZoom100, ui.actionZoom200, ui.actionZoom300, ui.actionZoom400,
        ui.actionKeepZoom, ui.actionRestoreFit, ui.actionActualPixels,
        ui.actionZoomIn, ui.actionZoomOut, ui.actionDontEnlargeSmallImagesOnFitting,
        ui.actionScrollWithCursorWhenZooming, ui.actionLoupeTool,
    });
    group(QVApplication::tr("Dual View", "Dual View Action Group"), {
        ui.actionDualView, ui.actionRightSideBook, ui.actionWideImageAsOneView,
        ui.actionFirstImageAsOneView, ui.actionSeparatePagesWhenWideImage,
    });
    group(QVApplication::tr("View", "View Action Group"), {
        ui.actionLargeToolbarIcons, ui.actionShowToolBar, ui.actionShowStatusBar,
        ui.actionShowPageBar, ui.actionThumbnailGrid, ui.actionShowMenuBar, ui.actionShowFullscreenSignage,
        ui.actionRestoreWindowState, ui.actionFullscreen, ui.actionExitApplicationOrFullscreen,
        ui.actionMaximizeOrNormal, ui.actionShowPanelSeparateWindow, ui.actionStayOnTop,
        ui.actionHideFolderFullscreen, ui.actionHideWindowScrollBars,
        ui.actionHideMouseCursorInFullscreen, ui.actionSortByFileName,
        ui.actionSortByFileNameDescending, ui.actionSortByFileSize,
        ui.actionSortByFileSizeDescending, ui.actionSortByModifiedTime,
        ui.actionSortByModifiedTimeDescending,
    });
    group(QVApplication::tr("ContextMenu", "ContextMenu Action Group"), {
        ui.actionContextMenu, ui.actionComparisonDifference, ui.actionOpenFiler, ui.actionOpenExif, ui.actionCopyPage,
        ui.actionCopyFile, ui.actionCopyAsPath, ui.actionRecyclePage, ui.actionDeletePage, ui.actionMailAttachment,
        ui.actionRenameImageFile,
    });
    group(QVApplication::tr("Scaling", "Scaling Action Group"), {
        ui.actionShaderNearestNeighbor, ui.actionShaderCpuArea, ui.actionShaderBilinear,
        ui.actionShaderCpuBicubic, ui.actionShaderCpuLanczos3, ui.actionShaderCpuEwaLanczosSharp,
        ui.actionBackgroundScaling, ui.actionToggleArea,
#ifndef QV_WITHOUT_OPENGL
        ui.actionShaderBicubic, ui.actionShaderLanczos,
#endif
        ui.actionShaderCpuSpline16, ui.actionShaderCpuSpline36, ui.actionShaderCpuMks2021,
        ui.actionShaderCpuEwaRobidouxSharp, ui.actionShaderCpuEwaMitchell, ui.actionSigmoidalUpscaling,
    });
    group(QVApplication::tr("Help", "Help Action Group"), {
        ui.actionOpenKeyConfig, ui.actionOpenMouseConfig, ui.actionOpenOptionsDialog,
        ui.actionProjectWeb, ui.actionCheckVersion, ui.actionAppVersion,
    });
    mouse.actions() = keys.actions();
    mouse.nameByGroups() = keys.nameByGroups();
}

QAction *ViewerShortcuts::actionFor(QKeySequence key)
{
    return keys.actions().value(keys.getNameByKey(key));
}

QAction *ViewerShortcuts::actionFor(QMouseValue event)
{
    return mouse.actions().value(mouse.getNameByValue(event));
}

QPoint ViewerShortcuts::scrollDirection(QKeyCombination key)
{
    if (key.keyboardModifiers() != Qt::NoModifier)
        return {};
    switch (key.key()) {
    case Qt::Key_Left:  return {-1, 0};
    case Qt::Key_Right: return {1, 0};
    case Qt::Key_Up:    return {0, -1};
    case Qt::Key_Down:  return {0, 1};
    default:            return {};
    }
}

void ViewerShortcuts::apply(bool scrolling)
{
    const auto &actions = keys.actions();
    for (auto it = actions.cbegin(); it != actions.cend(); ++it) {
        const auto sequence = keys.getKey(it.key());
        QList<QKeySequence> shortcuts;
        for (int i = 0; i < sequence.count(); ++i) {
            const auto combo = sequence[i];
            if (scrolling && !scrollDirection(combo).isNull())
                continue;
            shortcuts.append(QKeySequence(combo));
        }
        if (it.value()->shortcuts() != shortcuts)
            it.value()->setShortcuts(shortcuts);
    }
}
