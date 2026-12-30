#include "tst_viewer.h"
#include "brightnesswindow.h"
#include "catalog/catalogwindow.h"
#include "folderwindow.h"
#include "optionsdialog.h"
#include "pageslider.h"
#include <QImageReader>
#include <cmath>
#include <utility>
#ifdef QV_WITH_LUMINOR
#include "qluminor.h"
#endif
#ifdef _DEBUG
#include <crtdbg.h>
#endif

using namespace ViewerFixtures;

void ViewerTest::browsingOptions()
{
    auto *pages = window->findChild<PageManager *>();
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    const auto oldShader = profile.shader;
    auto *loop = action("actionLoopFolder");
    auto *bars = action("actionHideWindowScrollBars");
    auto *keep = action("actionKeepZoom");
    QVERIFY(pages && keep->isChecked() && !loop->isChecked() && !bars->isChecked());
    const auto restore = qScopeGuard([&] {
        keep->trigger();
        loop->setChecked(false);
        bars->setChecked(false);
        profile.view = oldView;
        profile.shader = oldShader;
        action("actionFitting")->setChecked(oldView.fitting);
        view->readyForPaint();
    });
    profile.view.dual = false;
    profile.view.scrollWithCursor = false;
    profile.view.fitting = true;
    profile.view.fitMode = qvEnums::FitToRect;
    profile.shader.effect = qvEnums::NearestNeighbor;
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    QImage large(2200, 1700, QImage::Format_RGB32);
    large.fill(Qt::blue);
    QVERIFY(large.save(folder.filePath("one.png")));
    QVERIFY(large.save(folder.filePath("two.png")));
    QVERIFY(pages->loadVolume(folder.path()));
    QCOMPARE(pages->size(), 2);
    view->on_prevPage_triggered();
    QCOMPARE(pages->currentPage(), 0);
    view->on_scaleUp_triggered();
    const auto manual = view->pages().front().scale();
    view->on_nextPage_triggered();
    QCOMPARE(view->pages().front().scale(), manual);
    loop->trigger();
    action("actionRestoreFit")->trigger();
    view->on_nextPage_triggered();
    QCOMPARE(pages->currentPage(), 0);
    QVERIFY(profile.view.fitting && action("actionFitting")->isChecked());
    view->on_scaleUp_triggered();
    pages->reloadCurrentPage();
    QVERIFY(!profile.view.fitting);
    const auto beforeChange = view->pages().front().scale();
    auto *actual = action("actionActualPixels");
    actual->trigger();
    QCOMPARE(view->pages().front().scale(), beforeChange);
    QVERIFY(actual->iconText().contains("image change", Qt::CaseInsensitive));
    view->on_prevPage_triggered();
    QCOMPARE(pages->currentPage(), 1);
    QCOMPARE(view->pages().front().scale(), 1.0);
    QVERIFY(!action("actionFitting")->isChecked());
    QTRY_VERIFY(view->horizontalScrollBar()->isVisible());
    bars->trigger();
    QTRY_VERIFY(!view->horizontalScrollBar()->isVisible() && !view->verticalScrollBar()->isVisible());
    QVERIFY(view->horizontalScrollBar()->maximum() > 0);
    view->horizontalScrollBar()->setValue(50);
    QCOMPARE(view->horizontalScrollBar()->value(), 50);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings settings(directory.filePath("viewer.ini"), QSettings::IniFormat);
    profile.write(settings);
    const auto saved = ViewerProfile::read(settings, 1920);
    QVERIFY(saved.window.hideWindowScrollBars && saved.view.loopFolder);
    QCOMPARE(saved.view.zoomOnChange, qvEnums::ActualPixels);
    pages->nextOnlyOnePage();
    QCOMPARE(pages->currentPage(), 0);
    pages->prevOnlyOnePage();
    QCOMPARE(pages->currentPage(), 1);
    loop->trigger();
    view->on_nextPage_triggered();
    QCOMPARE(pages->currentPage(), 1);
}

void ViewerTest::followFolderSelection()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    for (int i = 1; i <= 3; ++i)
        QVERIFY(QFile::copy(page(i), folder.filePath(QString::number(i) + ".png")));
    QVERIFY(pages->loadVolume(folder.path()));
    window->createFolderWindow(true, folder.path());
    auto *hide = action("actionHideFolderFullscreen");
    auto *full = action("actionFullscreen");
    const auto restore = qScopeGuard([&] {
        if (window->isFullScreen())
            full->trigger();
        hide->setChecked(false);
        window->closeAllDockedWindow();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    });
    auto *pane = window->findChild<FolderWindow *>();
    QVERIFY(pane && pane->isVisible());
    auto *tree = pane->findChild<QTreeView *>("folderView");
    QVERIFY(tree);
    QSignalSpy opened(pane, &FolderWindow::openVolume);
    QCOMPARE(tree->currentIndex().data().toString(), QString("1.png"));
    QVERIFY(pages->nextPage());
    QTRY_COMPARE(tree->currentIndex().data().toString(), QString("2.png"));
    QVERIFY(tree->selectionModel()->isSelected(tree->currentIndex()));
    const auto width = pane->width();
    hide->trigger();
    full->trigger();
    QTRY_VERIFY(!pane->isVisible() && !action("actionShowFolder")->isChecked());
    QVERIFY(pages->nextPage());
    full->trigger();
    QTRY_VERIFY(pane->isVisible() && action("actionShowFolder")->isChecked());
    QTRY_COMPARE(pane->width(), width);
    QTRY_COMPARE(tree->currentIndex().data().toString(), QString("3.png"));
    QCOMPARE(opened.count(), 0);
    const QDir other(liveFolders.filePath("followDirectOpen"));
    QVERIFY(other.mkpath("."));
    const auto direct = other.filePath("another.png");
    QVERIFY(QFile::copy(page(4), direct));
    window->loadVolume(direct);
    QTRY_COMPARE(tree->currentIndex().data().toString(), QString("another.png"));
    QCOMPARE(opened.count(), 0);
    full->trigger();
    action("actionShowFolder")->trigger();
    QVERIFY(pane->isVisible());
    action("actionShowFolder")->trigger();
    full->trigger();
    QVERIFY(!action("actionShowFolder")->isChecked());
}

void ViewerTest::thumbnailBrowsing()
{
    auto *pages = window->findChild<PageManager *>();
    auto *slider = window->findChild<PageSlider *>("pageSlider");
    auto *gridAction = action("actionThumbnailGrid");
    auto *barAction = action("actionShowPageBar");
    QVERIFY(pages && slider && gridAction && barAction);
    const bool showBar = barAction->isChecked();
    const auto direction = slider->layoutDirection();
    const auto restore = qScopeGuard([&] {
        if (auto *dialog = window->findChild<QDialog *>("thumbnailDialog"))
            dialog->reject();
        slider->setLayoutDirection(direction);
        if (barAction->isChecked() != showBar)
            barAction->trigger();
        action("actionShuffleFolder")->setChecked(false);
    });
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    QImage tile(300, 150, QImage::Format_RGB32);
    for (int i = 0; i < 96; ++i) {
        tile.fill(i == 95 ? Qt::blue : Qt::red);
        QVERIFY(tile.save(folder.filePath(QStringLiteral("%1.png").arg(i, 2, 10, QChar('0')))));
    }
    if (!showBar)
        barAction->trigger();
    QVERIFY(pages->loadVolume(folder.path()));
    QVERIFY(gridAction->isEnabled());
    QTRY_COMPARE(slider->maximum(), 96);
    QVERIFY(slider->isVisible());
    QVERIFY(!window->findChild<QListView *>("thumbnailGrid"));
    QVERIFY(!window->findChild<QFrame *>("thumbnailPreview"));

    const auto hover = [&](int x) {
        const QPoint point(x, slider->height() / 2);
        QMouseEvent move(QEvent::MouseMove, point, slider->mapToGlobal(point),
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(slider, &move);
    };
    slider->setLayoutDirection(Qt::LeftToRight);
    hover(slider->width() - 1);
    hover(1);
    QTRY_VERIFY(window->findChild<QLabel *>("thumbnailPicture"));
    auto *preview = window->findChild<QFrame *>("thumbnailPreview");
    auto *image = window->findChild<QLabel *>("thumbnailPicture");
    QVERIFY(preview && preview->isVisible());
    QTRY_VERIFY(!image->pixmap().isNull());
    QCOMPARE(image->pixmap().toImage().pixelColor(12, 12), QColor(Qt::red));
    QCOMPARE(pages->currentPage(), 0);
    slider->setLayoutDirection(Qt::RightToLeft);
    hover(1);
    QTRY_COMPARE(image->pixmap().toImage().pixelColor(12, 12), QColor(Qt::blue));
    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(slider, &leave);
    QVERIFY(!preview->isVisible());

    gridAction->trigger();
    auto *grid = window->findChild<QListView *>("thumbnailGrid");
    QVERIFY(grid && grid->isVisible());
    auto *model = grid->model();
    QCOMPARE(model->rowCount(), 96);
    QCOMPARE(grid->currentIndex().row(), 0);
    const auto pixels = [model](int i) { return model->index(i, 0).data(Qt::DecorationRole).value<QPixmap>(); };
    QCOMPARE(pixels(95).size(), QSize(256, 128)); // Already decoded by the hover.
    QTRY_VERIFY(!pixels(1).isNull());
    QVERIFY(!model->index(85, 0).data(Qt::DecorationRole).isValid());
    QTest::keyClick(grid, Qt::Key_Right);
    QCOMPARE(grid->currentIndex().row(), 1);
    QTest::keyClick(grid, Qt::Key_Return);
    QTRY_VERIFY(!grid->isVisible());
    QTRY_COMPARE(pages->currentPage(), 1);
    gridAction->trigger();
    QCOMPARE(grid->currentIndex().row(), 1);
    grid->scrollToBottom();
    QTRY_VERIFY(!pixels(94).isNull());
    QTest::mouseClick(grid->viewport(), Qt::LeftButton, Qt::NoModifier, grid->visualRect(model->index(95, 0)).center());
    QTRY_COMPARE(pages->currentPage(), 95);
    QCOMPARE(pages->currentPageName(), QString("95.png"));

    action("actionShuffleFolder")->setChecked(true);
    gridAction->trigger();
    QCOMPARE(grid->currentIndex().data().toString(), QString("95.png"));
    QCOMPARE(grid->currentIndex().row(), 0);
    QTRY_VERIFY(!pixels(0).isNull());
    QCOMPARE(pixels(0).toImage().pixelColor(10, 10), QColor(Qt::blue));
    QVERIFY(tile.save(folder.filePath("new.png")));
    QTRY_COMPARE(model->rowCount(), 97);
    // Appended while shuffled, so it remains at the tail until the next sort.
    QVERIFY(writeBytes(folder.filePath("broken.png"), "invalid image"));
    QTRY_COMPARE(model->rowCount(), 98);
    grid->scrollToBottom();
    const auto invalid = model->index(97, 0);
    QTRY_VERIFY(invalid.data(Qt::DecorationRole).isValid());
    QVERIFY(pixels(97).isNull());
    QTest::keyClick(grid, Qt::Key_Escape);
    QVERIFY(!grid->isVisible());
    QCOMPARE(pages->currentPageName(), QString("95.png"));
}

void ViewerTest::archiveThumbnails()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const auto dir = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir();
    for (const auto &book : {QStringLiteral("pages.cbz"), QStringLiteral("pages.7z")}) {
        QVERIFY(pages->loadVolume(dir.filePath(book)));
        action("actionThumbnailGrid")->trigger();
        auto *grid = window->findChild<QListView *>("thumbnailGrid");
        QVERIFY(grid && grid->isVisible());
        const auto close = qScopeGuard([&] { if (grid->isVisible()) grid->window()->close(); });
        auto *model = grid->model();
        QCOMPARE(model->rowCount(), 12);
        const auto index = model->index(1, 0);
        QTRY_VERIFY(!index.data(Qt::DecorationRole).value<QPixmap>().isNull());
        QTest::keyClick(grid, Qt::Key_Escape);
        QCOMPARE(pages->currentPage(), 0);
    }
}

void ViewerTest::viewActions()
{
    const QImage upright = view->viewport()->grab().toImage();
    QElapsedTimer clock;
    clock.start();
    action("actionZoomIn")->trigger();
    QTRY_VERIFY(view->viewport()->grab().toImage() != upright);
    if (!functionalOnly)
        measurements["zoomMs"] = clock.nsecsElapsed() / 1e6;
    const QImage enlarged = view->viewport()->grab().toImage();
    action("actionZoomOut")->trigger();
    QTRY_VERIFY(view->viewport()->grab().toImage() != enlarged);
    if (!action("actionFitting")->isChecked())
        action("actionFitting")->trigger();
    const QImage fitted = view->viewport()->grab().toImage();
    action("actionRotate")->trigger();
    QTRY_VERIFY(view->viewport()->grab().toImage() != fitted);
    for (int i = 0; i < 3; ++i)
        action("actionRotate")->trigger();
    QTRY_COMPARE(view->viewport()->grab().toImage(), fitted);
    action("actionDualView")->trigger();
    QTRY_VERIFY(qApp->profile().view.dual);
    QTRY_VERIFY(view->scene()->items().size() >= 2);
    QVERIFY(window->grab().save("dual.png"));
    action("actionDualView")->trigger();
    QTRY_VERIFY(!qApp->profile().view.dual);
    action("actionFullscreen")->trigger();
    QTRY_VERIFY(window->isFullScreen());
    action("actionFullscreen")->trigger();
    QTRY_VERIFY(!window->isFullScreen());
    const int before = paints;
    clock.restart();
    window->resize(1160, 780);
    QVERIFY(waitForPage(8, before, clock) >= 0);
    if (!functionalOnly)
        measurements["resizeMs"] = clock.nsecsElapsed() / 1e6;
}

#ifdef QV_WITH_LUMINOR
void ViewerTest::adjustmentPixels()
{
    QImage ramp(256, 17, QImage::Format_ARGB32);
    for (int y = 0; y < ramp.height(); ++y)
        for (int x = 0; x < ramp.width(); ++x)
            ramp.setPixel(x, y, qRgba(x, 255 - x, y, x ^ 0x55));

    QJsonObject hashes;
    const auto check = [&](QString key, float brightness, float contrast, float gamma) {
        const auto result = QLuminor::toLuminor(ramp, brightness, contrast, gamma);
        QCOMPARE(result.size(), ramp.size());
        QCOMPARE(result.format(), ramp.format());
        for (int x = 0; x < ramp.width(); ++x) {
            const auto color = result.pixelColor(x, 0);
            const double level = ((x + brightness) / 255.0 - 0.5) * contrast + 0.5;
            const int expected = int(255 * std::pow(qBound(0., level, 1.), 1. / gamma));
            QVERIFY(qAbs(color.red() - expected) <= 1);
            QCOMPARE(color.alpha(), x ^ 0x55);
        }
        const QByteArrayView pixels(reinterpret_cast<const char *>(result.constBits()), result.sizeInBytes());
        hashes[key] = QString::fromLatin1(QCryptographicHash::hash(pixels, QCryptographicHash::Sha256).toHex());
    };
    check("brightness", 20, 1, 1);
    check("contrast", 0, 0.75f, 1);
    check("gamma", 0, 1, 2);
    measurements["adjustments"] = hashes;
}

void ViewerTest::adjustmentLayout_data()
{
    QTest::addColumn<int>("width");
    QTest::addColumn<QImage::Format>("format");
    QTest::newRow("padded-rgb") << 19 << QImage::Format_RGB888;
    QTest::newRow("padded-gray") << 17 << QImage::Format_Grayscale8;
    QTest::newRow("rgb32") << 19 << QImage::Format_RGB32;
    QTest::newRow("narrow-rgba") << 2 << QImage::Format_ARGB32;
}

void ViewerTest::adjustmentLayout()
{
    QFETCH(int, width);
    QFETCH(QImage::Format, format);
    QImage source(width, 17, format);
    source.fill(QColor(48, 48, 48));
    source.setColorSpace(QColorSpace::SRgb);
    const auto result = QLuminor::toLuminor(source, 20, 1, 1);
    QCOMPARE(result.size(), source.size());
    for (int y = 0; y < result.height(); ++y) {
        const auto color = result.pixelColor(width - 1, y);
        QVERIFY(qAbs(color.red() - 68) <= 1);
        QCOMPARE(color.alpha(), 255);
    }
    QCOMPARE(result.colorSpace(), source.colorSpace());
}

void ViewerTest::adjustmentControls()
{
    auto *toggle = action("actionShowRetouchWindow");
    toggle->trigger();
    QTRY_VERIFY(toggle->isChecked());
    auto *reset = window->findChild<QPushButton *>("resetButton");
    QVERIFY(reset);
    QTRY_COMPARE(center(), pageColor(8));
    for (const char *name : {"sliderBrightness", "sliderContrast", "sliderGamma"}) {
        auto *slider = window->findChild<QSlider *>(name);
        QVERIFY(slider);
        QCOMPARE(slider->value(), 0);
        slider->setValue(15);
        QTRY_VERIFY(center() != pageColor(8));
        reset->click();
        QCOMPARE(slider->value(), 0);
        QTRY_COMPARE(center(), pageColor(8));
    }
    toggle->trigger();
    QTRY_VERIFY(!toggle->isChecked());
}

#endif

void ViewerTest::switchDockedPanels()
{
    auto *splitter = window->findChild<QSplitter *>("catalogSplitter");
    QVERIFY(splitter);
    const auto cleanup = qScopeGuard([&] { window->closeAllDockedWindow(); });
    window->createFolderWindow(true, root());
    auto *folder = window->findChild<FolderWindow *>();
    QVERIFY(folder);
    QPointer<FolderWindow> old = folder;
    window->createCatalogWindow(true);
    QCOMPARE(qApp->profile().window.startupPanel, qvEnums::CatalogStartup);
    QVERIFY(!action("actionShowFolder")->isChecked());
    QCOMPARE(splitter->count(), 2);
    QTRY_VERIFY(!old);
    QPointer<CatalogWindow> catalog = window->findChild<CatalogWindow *>();
    QVERIFY(catalog);
    window->createFolderWindow(true, root());
    QCOMPARE(qApp->profile().window.startupPanel, qvEnums::FolderStartup);
    QCOMPARE(splitter->count(), 2);
    QTRY_VERIFY(!catalog);
    QPointer<FolderWindow> current = window->findChild<FolderWindow *>();
    QVERIFY(current);
    current->close();
    QVERIFY(!action("actionShowFolder")->isChecked());
    QCOMPARE(splitter->count(), 1);
    QTRY_VERIFY(!current);
}

#ifdef QV_WITH_LUMINOR
void ViewerTest::closeAdjustmentPanel()
{
    auto *toggle = action("actionShowRetouchWindow");
    const auto cleanup = qScopeGuard([&] { if (toggle->isChecked()) toggle->trigger(); });
    for (int i = 0; i < 3; ++i) {
        window->createBrightnessWindow(false);
        QPointer<BrightnessWindow> panel;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *candidate = qobject_cast<BrightnessWindow *>(widget))
                panel = candidate;
        }
        QVERIFY(panel && panel->isVisible());
        QVERIFY(toggle->isChecked());
        panel->close();
        QVERIFY(!toggle->isChecked());
        QTRY_VERIFY(!panel);
        QCOMPARE(qApp->profile().window.startupPanel, qvEnums::NoViewStartup);
    }
}

#endif

void ViewerTest::exif()
{
    auto *open = action("actionOpenExif");
    window->loadVolume(page(2));
    QTRY_VERIFY(window->windowTitle().contains("02.png"));
    open->trigger();
    QVERIFY(!window->findChild<QWidget *>("ExifDialog"));

    window->loadVolume(root() + "/fixtures/formats/oriented.jpg");
    QTRY_VERIFY(window->windowTitle().contains("oriented.jpg"));
    for (int i = 0; i < 3; ++i) {
        open->trigger();
        QPointer<QWidget> panel = window->findChild<QWidget *>("ExifDialog");
        QVERIFY(panel);
        QTRY_VERIFY(panel->isVisible() && open->isChecked());
        if (i == 0) {
            // EXIF is already usable. Wait for the folder index only for
            // the full-window capture, which includes the page counter.
            auto *pages = window->findChild<PageManager *>();
            QVERIFY(pages);
            QTRY_VERIFY(!pages->openingImage());
            QCOMPARE(pages->currentPageName(), QString("oriented.jpg"));
            QVERIFY(window->grab().save("exif.png"));
        }
        auto *box = panel->findChild<QDialogButtonBox *>("buttonBox");
        QVERIFY(box && box->button(QDialogButtonBox::Close));
        QTest::mouseClick(box->button(QDialogButtonBox::Close), Qt::LeftButton);
        QVERIFY(!open->isChecked());
        QTRY_VERIFY(panel.isNull());
    }
}

void ViewerTest::animation()
{
    // Two 2x2 frames with 100 ms delays, an infinite loop and a shared
    // red/blue palette. A clear code before each pixel keeps LZW at 3 bits.
    const auto gif = QByteArray::fromHex(
        "47494638396102000200800000ff00000000ff"
        "21ff0b4e45545343415045322e300301000000"
        "21f904000a0000002c00000000020002000002040441100500"
        "21f904000a0000002c00000000020002000002040cc33005003b");
    QVERIFY(QDir().mkpath("fixtures/animation"));
    const QString file = root() + "/fixtures/animation/cycle.gif";
    QVERIFY(writeBytes(file, gif));
    QImageReader reader(file);
    QCOMPARE(reader.imageCount(), 2);
    if (functionalOnly)
        QSKIP("Animation fixture ready, frame timing requires -ViewerRuns");
    window->loadVolume(file);
    QElapsedTimer clock;
    clock.start();
    int before = -1;
    double last = 0;
    QJsonArray deltas;
    QColor previous;
    while (clock.elapsed() < 3000 && deltas.size() < 6) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        if (before != paints) {
            const auto color = center();
            before = paints;
            if ((color == Qt::red || color == Qt::blue) && color != previous) {
                const double now = clock.nsecsElapsed() / 1e6;
                if (previous.isValid())
                    deltas.append(now - last);
                previous = color;
                last = now;
            }
        }
        QThread::msleep(1);
    }
    QCOMPARE(deltas.size(), 6);
    measurements["frameIntervalsMs"] = deltas;
}

void ViewerTest::shortcutGroups()
{
    auto &bindings = window->shortcuts();
    const auto &groups = bindings.keys.nameByGroups();
    // Both configuration dialogs should offer one row per action.
    QCOMPARE(groups.size(), bindings.keys.actions().size());
    QCOMPARE(bindings.mouse.nameByGroups(), groups);
    const auto names = groups.values();
    for (auto *item : std::as_const(bindings.keys.actions()))
        QCOMPARE(names.count(item->objectName()), 1);
}

void ViewerTest::scrollingShortcuts()
{
    auto &keys = window->shortcuts().keys;
    auto saved(keys);
    auto *rotate = action("actionRotate");
    const auto restore = qScopeGuard([&] {
        keys = saved;
        window->resetShortcutKeys();
    });
    const QKeySequence alternate("Ctrl+Shift+R");
    keys.updateKey("actionRotate", QKeySequence("Left, Right, Ctrl+Shift+R"));
    window->onScrollModeChanged(true);
    QCOMPARE(rotate->shortcuts(), QList<QKeySequence>{alternate});
    window->onScrollModeChanged(false);
    QCOMPARE(rotate->shortcuts().size(), 3);
}

void ViewerTest::firstViewerKey_data()
{
    QTest::addColumn<QString>("focus");
    QTest::addColumn<int>("key");
    for (const auto &name : {"image", "reactivated", "no-widget", "alt-switch"}) {
        QTest::newRow(qPrintable(QString(name) + "-fit")) << QString(name) << int(Qt::Key_0);
        QTest::newRow(qPrintable(QString(name) + "-escape")) << QString(name) << int(Qt::Key_Escape);
    }
}

void ViewerTest::firstViewerKey()
{
    QFETCH(QString, focus);
    QFETCH(int, key);
    auto *pages = window->findChild<PageManager *>();
    auto &keys = window->shortcuts().keys;
    auto previous(keys);
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    auto *fullscreen = action("actionFullscreen");
    auto *fit = action("actionFitToWindow");
    auto *escape = action("actionExitApplicationOrFullscreen");
    const auto restore = qScopeGuard([&] {
        if (window->isFullScreen())
            fullscreen->trigger();
        profile.view = oldView;
        action("actionFitting")->setChecked(oldView.fitting);
        keys = previous;
        window->resetShortcutKeys();
        view->readyForPaint();
        view->setFocus();
    });
    QVERIFY(pages && fullscreen && escape && fit);
    keys.updateKey("actionFitToWindow", QKeySequence("0"));
    window->resetShortcutKeys();
    profile.view.dual = false;
    profile.view.scrollWithCursor = true;
    QVERIFY(pages->loadVolume(QFileInfo(page(1)).absolutePath()));
    fullscreen->trigger();
    QTRY_VERIFY(window->isFullScreen());
    window->activateWindow();
    view->setFocus();
    QTRY_VERIFY(view->hasFocus());
    action("actionZoomIn")->trigger();
    QVERIFY(!profile.view.fitting);
    QWidget other;
    if (focus == "reactivated" || focus == "alt-switch") {
        if (focus == "alt-switch")
            QTest::keyPress(window->windowHandle(), Qt::Key_Alt);
        other.show();
        other.activateWindow();
        QTRY_VERIFY(other.isActiveWindow());
        window->activateWindow();
        QTRY_VERIFY(window->isActiveWindow());
        if (focus == "alt-switch")
            QTest::keyRelease(window->windowHandle(), Qt::Key_Alt);
    } else if (focus == "no-widget") {
        view->clearFocus();
        QVERIFY(!window->focusWidget());
    }
    QSignalSpy invoked(key == Qt::Key_0 ? fit : escape, &QAction::triggered);
    QTest::keyClick(window->windowHandle(), Qt::Key(key));
    QCOMPARE(invoked.count(), 1);
    if (key == Qt::Key_0) {
        QVERIFY(profile.view.fitting);
        QCOMPARE(profile.view.fitMode, qvEnums::FitToRect);
    } else {
        QVERIFY(!window->isFullScreen());
    }
}

void ViewerTest::cursorPanning_data()
{
    QTest::addColumn<QString>("event");
    for (const auto *name : {"move", "edge", "enter", "inactive", "new-viewport", "reactivate", "manual"})
        QTest::newRow(name) << QString(name);
}

void ViewerTest::cursorPanning()
{
    QFETCH(QString, event);
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    const auto oldFilter = profile.shader.effect;
    const auto restore = qScopeGuard([&] {
        profile.view = oldView;
        profile.shader.effect = oldFilter;
        action("actionFitting")->setChecked(oldView.fitting);
        view->readyForPaint();
        window->activateWindow();
        view->setFocus();
    });
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages && pages->loadVolume(QFileInfo(page(1)).absolutePath()));
    profile.view.dual = false;
    profile.view.splitWide = profile.view.loupe = false;
    profile.view.scrollWithCursor = event != "manual";
    profile.shader.effect = qvEnums::Bilinear;
    profile.view.fitMode = qvEnums::FitToRect;
    profile.view.dontEnlargeSmall = false;
    view->on_fitting_triggered(true);
    for (int i = 0; i < 6 && view->horizontalScrollBar()->maximum() == 0; ++i)
        view->on_scaleUp_triggered();
    QVERIFY(view->isScrollMode());
    QCOMPARE(view->scrollsManually(), event == "manual");
    auto *x = view->horizontalScrollBar();
    auto *y = view->verticalScrollBar();
    QVERIFY(x->maximum() > 0 && y->maximum() > 0);
    if (event == "new-viewport")
        view->setViewport(new QWidget);
    QWidget other;
    if (event == "inactive" || event == "reactivate") {
        other.show();
        other.activateWindow();
        QTRY_VERIFY(other.isActiveWindow());
    }
    auto *viewport = view->viewport();
    QVERIFY(viewport->hasMouseTracking());
    if (event == "reactivate") {
        // Use the offscreen plugin's virtual pointer only. After positioning
        // it, activation must recover the pan with no further mouse motion.
        if (QGuiApplication::platformName() != "offscreen")
            QSKIP("Requires the offscreen platform's virtual cursor");
        const auto oldCursor = QCursor::pos();
        const auto restorePointer = qScopeGuard([&] { QCursor::setPos(oldCursor); });
        const QPoint point(viewport->width() / 5, viewport->height() / 5);
        QCursor::setPos(viewport->mapToGlobal(point));
        QCoreApplication::processEvents();
        QCOMPARE(viewport->mapFromGlobal(QCursor::pos()), point);
        x->setValue(x->maximum());
        y->setValue(y->maximum());
        window->activateWindow();
        QTRY_VERIFY(window->isActiveWindow());
        QCOMPARE(x->value(), x->minimum());
        QCOMPARE(y->value(), y->minimum());
        return;
    }
    x->setValue(x->minimum());
    y->setValue(y->maximum());
    const QPoint point(event == "edge" ? viewport->width() - 2 : 4 * viewport->width() / 5,
                       viewport->height() / 5);
    const auto global = viewport->mapToGlobal(point);
    const auto scene = viewport->mapTo(window, point);
    if (event == "enter") {
        QEnterEvent enter(point, scene, global);
        QApplication::sendEvent(viewport, &enter);
    } else {
        QMouseEvent move(QEvent::MouseMove, point, scene, global, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
    }
    QCOMPARE(x->value(), event == "manual" ? x->minimum() : x->maximum());
    QCOMPARE(y->value(), event == "manual" ? y->maximum() : y->minimum());
    if (event == "inactive") {
        QVERIFY(other.isActiveWindow());
        window->activateWindow();
        QTRY_VERIFY(window->isActiveWindow());
    }
}

void ViewerTest::fullscreenViewportChange()
{
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    auto *fullscreen = action("actionFullscreen");
    auto *pages = window->findChild<PageManager *>();
    const auto restore = qScopeGuard([&] {
        window->closeAllDockedWindow();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (window->isFullScreen())
            fullscreen->trigger();
        profile.view = oldView;
        action("actionFitting")->setChecked(oldView.fitting);
        view->readyForPaint();
    });
    QVERIFY(pages && pages->loadVolume(QFileInfo(page(1)).absolutePath()));
    profile.view.fitMode = qvEnums::FitToWidth;
    profile.view.scrollWithCursor = true;
    profile.view.dontEnlargeSmall = profile.view.dual = false;
    view->on_fitting_triggered(true);
    fullscreen->trigger();
    QTRY_VERIFY(window->isFullScreen());
    const auto width = view->viewport()->width();
    window->createFolderWindow(true, pages->realVolumePath());
    QTRY_VERIFY(view->viewport()->width() < width);
    QCOMPARE(view->pages().front().bounds().width(),
             qreal(qRound(view->viewport()->width() * view->devicePixelRatioF())));
    window->activateWindow();
    QTRY_VERIFY(window->isActiveWindow());
}

void ViewerTest::viewerFocusControls()
{
    auto &keys = window->shortcuts().keys;
    auto previous(keys);
    auto *fit = action("actionFitToWindow");
    auto *fullscreen = action("actionFullscreen");
    const auto restore = qScopeGuard([&] {
        if (window->isFullScreen())
            fullscreen->trigger();
        keys = previous;
        window->resetShortcutKeys();
        view->setFocus();
    });
    keys.updateKey("actionFitToWindow", QKeySequence("0"));
    window->resetShortcutKeys();
    fullscreen->trigger();
    QTRY_VERIFY(window->isFullScreen() && window->isActiveWindow());
    QSignalSpy invoked(fit, &QAction::triggered);
    QSignalSpy escaped(action("actionExitApplicationOrFullscreen"), &QAction::triggered);
    QLineEdit editor(window);
    editor.show();
    editor.setFocus();
    QTRY_VERIFY(editor.hasFocus());
    QTest::keyClick(window->windowHandle(), Qt::Key_0);
    QCOMPARE(editor.text(), QString("0"));
    QTest::keyClick(window->windowHandle(), Qt::Key_Escape);
    QCOMPARE(invoked.count(), 0);
    QCOMPARE(escaped.count(), 0);
    QVERIFY(window->isFullScreen());
    editor.hide();
    view->setFocus();
    QTest::keyClick(window->windowHandle(), Qt::Key_0);
    QCOMPARE(invoked.count(), 1);
}

void ViewerTest::exifShortcut()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    auto *open = action("actionOpenExif");
    auto &keys = window->shortcuts().keys;
    const auto previous = keys.getKey("actionOpenExif");
    const auto restore = qScopeGuard([&] {
        if (window->isFullScreen())
            action("actionFullscreen")->trigger();
        window->closeAllDockedWindow();
        keys.updateKey("actionOpenExif", previous);
        window->resetShortcutKeys();
    });
    keys.updateKey("actionOpenExif", QKeySequence("Ctrl+E"));
    window->resetShortcutKeys();
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(dir.mkpath("."));
    const QString file = "camera & photo.jpg";
    QVERIFY(writeBytes(dir.filePath(file), taggedJpeg(3, false)));
    QVERIFY(QFile::copy(page(1), dir.filePath("plain.png")));
    QVERIFY(pages->loadVolume(dir.path()));
    window->createFolderWindow(true, dir.path());
    auto *tree = window->findChild<QTreeView *>("folderView");
    QVERIFY(tree);
    tree->setFocus();
    QVERIFY(tree->hasFocus());
    QTest::keyClick(window->windowHandle(), Qt::Key_E, Qt::ControlModifier);
    QPointer<QWidget> panel = window->findChild<QWidget *>("ExifDialog");
    QVERIFY(panel);
    QTRY_VERIFY(panel->isVisible() && open->isChecked());
    auto *copy = panel->findChild<QPushButton *>("btnClipboard");
    QVERIFY(copy);
    copy->click();
    QVERIFY(qApp->clipboard()->text().contains(file));
    pages->nextPage();
    QTRY_COMPARE(center(), pageColor(1));
    QVERIFY(!copy->isEnabled());
    pages->prevPage();
    QVERIFY(copy->isEnabled());

    view->setFocus();
    QTest::keyClick(view, Qt::Key_E, Qt::ControlModifier);
    QTRY_VERIFY(!panel);
    QVERIFY(!open->isChecked());
    action("actionFullscreen")->trigger();
    QTRY_VERIFY(window->isFullScreen());
    view->setFocus();
    QTest::keyClick(view, Qt::Key_E, Qt::ControlModifier);
    panel = window->findChild<QWidget *>("ExifDialog");
    QVERIFY(panel);
    QTRY_VERIFY(panel->isVisible() && open->isChecked());
    panel->close();
    QTRY_VERIFY(!panel);
    pages->nextPage();
    open->trigger();
    QVERIFY(!open->isChecked());
}

void ViewerTest::finiteAnimation()
{
    QFile looping(root() + "/fixtures/animation/cycle.gif");
    QVERIFY(looping.open(QIODevice::ReadOnly));
    QByteArray gif = looping.readAll();
    // Remove the repeat extension from our generated two-frame fixture.
    const auto repeat = QByteArray::fromHex("21ff0b4e45545343415045322e300301000000");
    QVERIFY(gif.contains(repeat));
    gif.replace(repeat, QByteArray());
    // Allow time to sample the first frame even on a busy test machine.
    gif.replace(QByteArray::fromHex("21f904000a00"), QByteArray::fromHex("21f904001e00"));
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    const auto file = folder.filePath("play-once.gif");
    QVERIFY(writeBytes(file, gif));
    QImageReader reader(file);
    QCOMPARE(reader.imageCount(), 2);
    QCOMPARE(reader.loopCount(), 0);
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    QObject observer;
    QPointer<QMovie> first;
    connect(manager, &PageManager::firstImageReady, &observer, [&] {
        if (!manager->size() && !view->pages().empty())
            first = view->pages().front().image().animation.data();
    });
    window->loadVolume(file);
    QTRY_VERIFY(view->pages().size() == 1 && view->pages().front().image().path == "play-once.gif");
    QTRY_VERIFY(!manager->openingImage());
    QVERIFY(first);
    QPointer<QMovie> movie = view->pages().front().image().animation.data();
    QCOMPARE(movie, first);
    QVERIFY(movie);
    QCOMPARE(movie->currentFrameNumber(), 0);
    QCOMPARE(center(), QColor(Qt::red));
    QTRY_COMPARE_WITH_TIMEOUT(movie->state(), QMovie::NotRunning, 1500);
    QCOMPARE(movie->currentFrameNumber(), 1);
    QTRY_COMPARE(center(), QColor(Qt::blue));
    window->loadVolume(page(5));
    QTRY_COMPARE(center(), pageColor(5));
    QTRY_VERIFY(!movie);
}

void ViewerTest::sliderStyleLifetime()
{
    QPointer<QStyle> shared = qApp->style();
    QObject *owner = shared->parent();
    for (int i = 0; i < 3; ++i) {
        QPointer<QStyle> local;
        {
            PageSlider slider(nullptr);
            slider.setOrientation(Qt::Horizontal);
            slider.setLayoutDirection(Qt::LeftToRight);
            slider.setRange(0, 100);
            slider.resize(400, 40);
            local = slider.style();
            QVERIFY(local != shared);
            QCOMPARE(shared->parent(), owner);
            QTest::mouseClick(&slider, Qt::LeftButton, Qt::NoModifier, QPoint(300, 20));
            QVERIFY(slider.value() > 65 && slider.value() < 85);
            QTest::mouseClick(&slider, Qt::RightButton, Qt::NoModifier, QPoint(100, 20));
            QVERIFY(slider.value() > 15 && slider.value() < 35);
        }
        QVERIFY(local.isNull());
        QVERIFY(shared && qApp->style() == shared);
    }
}

void ViewerTest::optionsLifetime()
{
    QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
    const auto initial = qApp->profile().window.statusFormat;
#ifdef _DEBUG
    _CrtMemState before{}, after{};
    constexpr int rounds = 32;
#else
    constexpr int rounds = 3;
#endif
    for (int i = 0; i < rounds; ++i) {
        QPointer<QLabel> preview;
        {
            OptionsDialog dialog(window);
            auto *custom = dialog.findChild<QRadioButton *>("radioButtonStatusBarUserDefined");
            auto *edit = dialog.findChild<QLineEdit *>("lineEditStatusBarUserStyle");
            preview = dialog.findChild<QLabel *>("labelStatusBarSample");
            QVERIFY(custom && edit && preview);
            custom->click();
            edit->setText("%n %s %m %2| %s %m");
            dialog.resetStatusbarSample();
            QCOMPARE(preview->text(), QString("11-12/20 1000x1200 50% | 1000x1200 50%"));
            dialog.reject();
        }
        QVERIFY(!preview);
        QCOMPARE(qApp->profile().window.statusFormat, initial);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
#ifdef _DEBUG
        if (i + 1 == rounds / 2)
            _CrtMemCheckpoint(&before);
#endif
    }
#ifdef _DEBUG
    // Process-wide counts also include Qt's lazy style and font caches.
    _CrtMemCheckpoint(&after);
    qInfo() << "Options second-half heap delta (blocks, bytes)"
            << qint64(after.lCounts[_NORMAL_BLOCK]) - qint64(before.lCounts[_NORMAL_BLOCK])
            << qint64(after.lSizes[_NORMAL_BLOCK]) - qint64(before.lSizes[_NORMAL_BLOCK]);
    QVERIFY(_CrtCheckMemory());
#endif
}

void ViewerTest::slideshowLifetime()
{
    window->loadVolume(page(3));
    QTRY_COMPARE(center(), pageColor(3));
    QVERIFY(!view->isSlideShow());
    bool activeOnStart = false;
    QObject observer;
    connect(view, &ImageView::slideShowStarted, &observer, [&] {
        activeOnStart = view->isSlideShow();
    });
    auto stop = qScopeGuard([&] {
        if (view->isSlideShow())
            view->toggleSlideShow();
    });
    const auto initial = view->findChildren<QTimer *>(Qt::FindDirectChildrenOnly);
    view->toggleSlideShow();
    QVERIFY(activeOnStart);
    QPointer<QTimer> timer;
    for (auto *child : view->findChildren<QTimer *>(Qt::FindDirectChildrenOnly)) {
        if (!initial.contains(child) && child->isActive())
            timer = child;
    }
    QVERIFY(timer);
    QCOMPARE(timer->interval(), qApp->profile().slideshow.intervalMs);
    action("actionNextPage")->trigger();
    QTRY_COMPARE(center(), pageColor(4));
    QVERIFY(!view->isSlideShow());
    QTRY_VERIFY(!timer);
}

void ViewerTest::changeSlideshowOrder()
{
    window->loadVolume(page(3));
    QTRY_COMPARE(center(), pageColor(3));
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const auto random = qApp->profile().slideshow.random;
    auto restore = qScopeGuard([&] {
        pages->onSlideShowStopped();
        qApp->profile().slideshow.random = random;
    });
    qApp->profile().slideshow.random = true;
    pages->onSlideShowStarted();
    QVERIFY(pages->nextPage());
    QCOMPARE(pages->currentPage(), 1);
    qApp->profile().slideshow.random = false;
    pages->onSlideShowStopped();
    QCOMPARE(pages->currentPage(), 0);
    QTRY_COMPARE(center(), pageColor(0));
    QVERIFY(pages->nextPage());
    QTRY_COMPARE(center(), pageColor(1));

    // Enabling random order is a preference for the next slideshow.
    pages->onSlideShowStarted();
    qApp->profile().slideshow.random = true;
    pages->onSlideShowStopped();
    QCOMPARE(pages->currentPage(), 1);
}

void ViewerTest::touchNavigation_data()
{
    QTest::addColumn<bool>("rtl");
    QTest::newRow("left-to-right") << false;
    QTest::newRow("right-to-left") << true;
}

void ViewerTest::touchNavigation()
{
    QFETCH(bool, rtl);
    const auto original = qApp->profile().view.rightToLeft;
    const auto restore = qScopeGuard([&] { qApp->profile().view.rightToLeft = original; });
    qApp->profile().view.rightToLeft = rtl;
    window->loadVolume(page(6));
    QTRY_COMPARE(center(), pageColor(6));
    auto *device = QTest::createTouchDevice();
    auto *area = view->viewport();
    const int y = area->height() * 9 / 10;
    const QPoint start(area->width() * 2 / 3, y);
    const QPoint end(area->width() / 3, y);
    QSignalSpy left(action("actionTurnPageOnLeft"), &QAction::triggered);
    QSignalSpy right(action("actionTurnPageOnRight"), &QAction::triggered);
    auto swipe = QTest::touchEvent(area, device, false);
    swipe.press(0, start, area).commit();
    swipe.move(0, end, area).commit();
    swipe.release(0, end, area).commit();
    QCOMPARE(right.count(), 1);
    QTRY_COMPARE(center(), pageColor(rtl ? 5 : 7));

    // A tap after a swipe cannot reuse the previous drag distance.
    swipe.press(0, start, area).commit();
    swipe.move(0, start + QPoint(1, 0), area).commit();
    swipe.release(0, start, area).commit();
    QCOMPARE(right.count(), 1);
    QCOMPARE(left.count(), 0);

    swipe.press(0, end, area).commit();
    swipe.move(0, QPoint(area->width() / 2, y), area).commit();
    swipe.release(0, start, area).commit();
    QCOMPARE(left.count(), 1);
    QTRY_COMPARE(center(), pageColor(6));
}

void ViewerTest::touchPinch()
{
    window->loadVolume(page(6));
    QTRY_COMPARE(center(), pageColor(6));
    auto *device = QTest::createTouchDevice();
    auto *area = view->viewport();
    const auto initial = view->transform();
    const auto reset = qScopeGuard([&] { view->setTransform(initial); });
    const QPoint center = area->rect().center();
    const QPoint a = center - QPoint(30, 0), b = center + QPoint(30, 0);
    const QPoint c = center - QPoint(60, 0), d = center + QPoint(60, 0);
    auto touch = QTest::touchEvent(area, device, false);
    // Coincident touch points have no initial distance for scaling.
    touch.press(0, center, area).press(1, center, area).commit();
    touch.move(0, c, area).move(1, d, area).commit();
    touch.release(0, c, area).release(1, d, area).commit();
    QCOMPARE(view->transform(), initial);
    for (const bool cancel : {true, false}) {
        touch.press(0, a, area).press(1, b, area).commit();
        touch.move(0, c, area).move(1, d, area).commit();
        QCOMPARE(view->transform().m11(), initial.m11() * 2);
        if (cancel) {
            QTouchEvent event(QEvent::TouchCancel, device);
            QCoreApplication::sendEvent(view, &event);
        }
        touch.release(0, c, area).release(1, d, area).commit();
        QCOMPARE(view->transform().m11(), initial.m11() * (cancel ? 1 : 2));
    }
    // Two separate two-finger taps reset an existing pinch.
    for (int i = 0; i < 2; ++i) {
        touch.press(0, a, area).press(1, b, area).commit();
        touch.release(0, a, area).release(1, b, area).commit();
        QCOMPARE(view->transform().m11(), initial.m11() * (i ? 1 : 2));
    }
}

void ViewerTest::closeWithDetachedPanel()
{
    // Keep this last. Closing the main window should retire independent
    // panels without losing the choice to reopen them next session.
    QApplication::setQuitOnLastWindowClosed(false);
    window->createFolderWindow(false, root());
    QPointer<FolderWindow> pane;
    for (auto *widget : QApplication::topLevelWidgets()) {
        if (auto *folder = qobject_cast<FolderWindow *>(widget))
            pane = folder;
    }
    QVERIFY(pane && pane->isVisible());
    const auto width = qApp->profile().folder.width;
    pane->resize(width + 53, 360);
    QCoreApplication::processEvents();
    const int dockedWidth = qApp->profile().folder.width;
    QVERIFY(window->close());
    QVERIFY(!pane || !pane->isVisible());
    QTRY_VERIFY(!pane);
    QCOMPARE(dockedWidth, width);
    QCOMPARE(qApp->profile().window.startupPanel, qvEnums::FolderStartup);
}
