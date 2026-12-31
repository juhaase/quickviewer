#include "tst_viewer.h"
#include "comparisondialog.h"
#include "pageslider.h"
#include <cmath>

using namespace ViewerFixtures;
using Scale = qvEnums::DifferenceScale;

namespace {
bool writeTile(const QString &path, QSize size, QRgb rgb)
{
    QImage tile(size, QImage::Format_RGB32);
    tile.fill(rgb);
    return tile.save(path);
}
}

void ViewerTest::comparisonPixels()
{
    QImage a(3, 1, QImage::Format_RGB32);
    QImage b(3, 1, QImage::Format_RGB888);
    a.fill(qRgb(100, 100, 100));
    b.setPixel(0, 0, qRgb(100, 100, 100));
    b.setPixel(1, 0, qRgb(140, 60, 110));
    b.setPixel(2, 0, qRgb(99, 101, 80));
    const auto gray = qRgb(128, 128, 128);
    for (auto mode : {Scale::Direct, Scale::Half, Scale::Normalized, Scale::Logarithmic}) {
        const auto same = FolderComparison::difference(a, a, mode);
        QCOMPARE(same.size(), a.size());
        QCOMPARE(same.pixel(2, 0), gray);
        const auto result = FolderComparison::difference(a, b, mode);
        QCOMPARE(result.pixel(0, 0), gray);
        QCOMPARE(result.format(), QImage::Format_RGB32);
        const auto reversed = FolderComparison::difference(b, a, mode);
        for (int x = 0; x < a.width(); ++x) {
            for (int shift : {0, 8, 16})
                QCOMPARE(int((result.pixel(x, 0) >> shift & 255) + (reversed.pixel(x, 0) >> shift & 255)), 256);
        }
    }
    QCOMPARE(FolderComparison::difference(a, b, Scale::Direct).pixel(1, 0), qRgb(168, 88, 138));
    QCOMPARE(FolderComparison::difference(a, b, Scale::Half).pixel(1, 0), qRgb(148, 108, 133));
    const auto normalized = FolderComparison::difference(a, b, Scale::Normalized);
    QCOMPARE(normalized.pixel(1, 0), qRgb(255, 1, 160));
    QCOMPARE(normalized.pixel(2, 0), qRgb(125, 131, 64));
    const auto log = FolderComparison::difference(a, b, Scale::Logarithmic);
    QCOMPARE(log.pixel(1, 0), qRgb(255, 1, 210));
    QCOMPARE(log.pixel(2, 0), qRgb(104, 152, 24));
    a.fill(Qt::black);
    b.fill(Qt::white);
    for (auto mode : {Scale::Direct, Scale::Half}) {
        QCOMPARE(FolderComparison::difference(a, b, mode).pixel(0, 0), qRgb(255, 255, 255));
        QCOMPARE(FolderComparison::difference(b, a, mode).pixel(0, 0), qRgb(0, 0, 0));
    }
    a = a.convertToFormat(QImage::Format_ARGB32);
    b = b.convertToFormat(QImage::Format_ARGB32);
    a.fill(qRgba(0, 255, 0, 0));
    b.fill(qRgba(255, 0, 255, 0));
    b.setPixel(1, 0, qRgb(140, 140, 140));
    const auto alpha = FolderComparison::difference(a, b, Scale::Direct);
    QCOMPARE(alpha.pixel(0, 0), gray);
    QCOMPARE(alpha.pixel(1, 0), qRgb(140, 140, 140));
    QVERIFY(FolderComparison::difference(a, {}, Scale::Direct).isNull());
    QVERIFY(FolderComparison::difference(a, b.copy(0, 0, 2, 1), Scale::Direct).isNull());
}

void ViewerTest::comparisonRows()
{
    // Odd width, padded scanlines and a peak in the scalar tail of the last row.
    constexpr int width = 521, height = 271;
    QVector<QRgb> left((width + 3) * height, qRgb(255, 0, 0));
    QVector<QRgb> right((width + 5) * height, qRgb(0, 255, 0));
    QImage a(reinterpret_cast<uchar *>(left.data()), width, height, (width + 3) * 4, QImage::Format_RGB32);
    QImage b(reinterpret_cast<uchar *>(right.data()), width, height, (width + 5) * 4, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int v = (x + 3 * y) % 192;
            a.setPixel(x, y, qRgb(v, 191 - v, 80));
            b.setPixel(x, y, qRgb(191 - v, v, v));
        }
    }
    for (const int peak : {197, 255}) {
        a.setPixel(width - 1, height - 1, qRgb(0, peak, 0));
        b.setPixel(width - 1, height - 1, qRgb(peak, 0, 0));
        for (auto mode : {Scale::Direct, Scale::Half, Scale::Normalized, Scale::Logarithmic}) {
            const auto result = FolderComparison::difference(a, b, mode);
            QCOMPARE(result.size(), a.size());
            const auto channel = [=](int d) {
                int v = std::abs(d);
                if (mode == Scale::Half)
                    v = (v + 1) / 2;
                if (mode == Scale::Normalized)
                    v = qRound(127.0 * v / peak);
                if (mode == Scale::Logarithmic)
                    v = qRound(127.0 * std::log1p(v) / std::log1p(peak));
                return qBound(0, 128 + (d < 0 ? -v : v), 255);
            };
            for (int y = 0; y < height; ++y) {
                for (int x = 0; x < width; ++x) {
                    const auto l = a.pixel(x, y), r = b.pixel(x, y);
                    const auto expected = qRgb(channel(qRed(r) - qRed(l)), channel(qGreen(r) - qGreen(l)),
                                               channel(qBlue(r) - qBlue(l)));
                    if (result.pixel(x, y) != expected)
                        QCOMPARE(result.pixel(x, y), expected);
                }
            }
        }
    }
}

void ViewerTest::comparisonLayout()
{
    PageLayout layout{{612, 400}, qvEnums::FitToRect, 1, 1, false, true, true, false};
    layout.comparison = PageLayout::Comparison{{100, 200}, {200, 80}, {300, 300}, 12, false};
    const auto panel = [&](int i, int turn = 0) { return layout.place({}, i, turn, PageLayout::Whole); };
    QCOMPARE(panel(0).visible, QRect(0, 0, 200, 400));
    QCOMPARE(panel(1).visible, QRect(212, 120, 400, 160));
    QCOMPARE(panel(0).scale, panel(1).scale);
    layout.fit = qvEnums::FitToRealSize;
    layout.screenPpi = {150, 150};
    QCOMPARE(panel(0).scale, 0.5);
    QCOMPARE(panel(1).scale, 0.5);
    layout.fit = qvEnums::NoFitting;
    layout.zoom = 3;
    QCOMPARE(panel(0, 90).visible.size(), QSize(600, 300));
    QCOMPARE(panel(1, 90).visible.size(), QSize(240, 600));
    layout.comparison->right = layout.comparison->left;
    layout.comparison->difference = true;
    layout.fit = qvEnums::FitToWidth;
    QCOMPARE(panel(0).visible.width(), 196);
    QCOMPARE(panel(2).visible, QRect(416, 4, 196, 392));
    layout.fit = qvEnums::FitToHeight;
    QCOMPARE(panel(2).visible, QRect(424, 0, 200, 400));
    layout.fit = qvEnums::FitToRect;
    layout.preventEnlargement = true;
    QCOMPARE(panel(0).visible, QRect(144, 100, 100, 200));
    QCOMPARE(panel(2).full.size(), panel(0).full.size());
}

void ViewerTest::comparisonDialog()
{
    auto *pages = window->findChild<PageManager *>();
    auto *compare = action("actionCompareFolders");
    auto *menu = window->findChild<QMenu *>("menuFile");
    QVERIFY(pages && compare && menu && menu->actions().contains(compare));
    QCOMPARE(window->shortcuts().keys.actions().value("actionCompareFolders"), compare);
    auto &profile = qApp->profile();
    const auto saved = profile.comparison;
    const auto restore = qScopeGuard([&] {
        profile.comparison = saved;
        pages->loadVolume(QFileInfo(page(1)).absolutePath());
    });
    profile.comparison = {};
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("a"));
    QVERIFY(folder.mkpath("b"));
    const auto left = folder.filePath("a");
    const auto right = folder.filePath("b");
    QVERIFY(pages->loadVolume(QFileInfo(page(1)).absolutePath()));
    const auto originalPath = pages->currentPagePath();
    QObject context;
    bool visited = false;
    QTimer::singleShot(0, &context, [&] {
        auto *dialog = window->findChild<ComparisonDialog *>();
        QVERIFY(dialog);
        auto reject = qScopeGuard([&] { dialog->reject(); });
        auto *a = dialog->findChild<QLineEdit *>("comparisonLeft");
        auto *b = dialog->findChild<QLineEdit *>("comparisonRight");
        auto *show = dialog->findChild<QCheckBox *>("comparisonDifference");
        auto *mode = dialog->findChild<QComboBox *>("comparisonScale");
        auto *buttons = dialog->findChild<QDialogButtonBox *>();
        auto *status = dialog->findChild<QLabel *>("comparisonStatus");
        QVERIFY(a && b && mode && show && buttons && status);
        auto *ok = buttons->button(QDialogButtonBox::Ok);
        QVERIFY(!ok->isEnabled() && !mode->isEnabled());
        QCOMPARE(mode->count(), 4);
        a->setText(left);
        b->setText(folder.filePath("missing"));
        ok->click();
        QTRY_VERIFY(ok->isEnabled());
        QVERIFY(status->isVisible());
        const auto missing = status->text();
        b->setText(right);
        ok->click();
        QTRY_VERIFY(ok->isEnabled());
        QVERIFY(status->isVisible() && status->text() != missing);
        QCOMPARE(pages->currentPagePath(), originalPath);
        QVERIFY(writeTile(folder.filePath("a/one.png"), {80, 120}, qRgb(44, 55, 66)));
        show->click();
        QVERIFY(mode->isEnabled());
        mode->setCurrentIndex(mode->findData(int(Scale::Logarithmic)));
        a->setText(QDir::toNativeSeparators(left));
        QVERIFY(dialog->grab().save("comparison-dialog.png"));
        visited = true;
        reject.dismiss();
        ok->click();
    });
    QTimer::singleShot(10000, &context, [this] {
        if (auto *dialog = window->findChild<ComparisonDialog *>())
            dialog->reject();
    });
    compare->trigger();
    QVERIFY(visited);
    QTRY_COMPARE(pages->currentPageCount(), 2);
    QVERIFY(pages->comparing());
    QCOMPARE(pages->size(), 1);
    QCOMPARE(profile.comparison.left, left);
    QCOMPARE(profile.comparison.right, right);
    QVERIFY(profile.comparison.difference);
    QCOMPARE(profile.comparison.scale, Scale::Logarithmic);
    QCOMPARE(view->pages().front().bounds().size(), view->pages().back().bounds().size());
    QVERIFY(window->grab().save("comparison-missing.png"));
    QSettings settings(folder.filePath("test.ini"), QSettings::IniFormat);
    profile.write(settings);
    settings.sync();
    const auto loaded = ViewerProfile::read(settings, 1920).comparison;
    QCOMPARE(loaded.left, left);
    QCOMPARE(loaded.right, right);
    QCOMPARE(loaded.scale, Scale::Logarithmic);
    QVERIFY(loaded.difference);
    const auto before = pages->currentPageContent().first().pixels.cacheKey();
    QTimer::singleShot(0, &context, [&] {
        auto *dialog = window->findChild<ComparisonDialog *>();
        QVERIFY(dialog);
        const auto reject = qScopeGuard([&] { dialog->reject(); });
        auto *a = dialog->findChild<QLineEdit *>("comparisonLeft");
        auto *b = dialog->findChild<QLineEdit *>("comparisonRight");
        QCOMPARE(QDir::fromNativeSeparators(a->text()), left);
        QCOMPARE(QDir::fromNativeSeparators(b->text()), right);
        a->setText(right);
    });
    compare->trigger();
    QCOMPARE(profile.comparison.left, left);
    QCOMPARE(pages->currentPageContent().first().pixels.cacheKey(), before);
}

void ViewerTest::comparisonDifferenceToggle()
{
    auto *pages = window->findChild<PageManager *>();
    auto *menu = window->findChild<QMenu *>("menuContextMenu");
    auto *toggle = window->findChild<QAction *>("actionComparisonDifference");
    QVERIFY(pages && menu && toggle && menu->actions().contains(toggle));
    QVERIFY(toggle->isCheckable() && !toggle->isVisible());
    QCOMPARE(window->shortcuts().keys.actions().value(toggle->objectName()), toggle);
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    const auto saved = profile.comparison;
    const auto restore = qScopeGuard([&] {
        menu->hide();
        profile.comparison = saved;
        profile.view = oldView;
        action("actionFitting")->setChecked(oldView.fitting);
        pages->loadVolume(QFileInfo(page(1)).absolutePath());
    });
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("a") && folder.mkpath("b"));
    const auto a = folder.filePath("a"), b = folder.filePath("b");
    const QSize size(660, 400);
    for (int i = 1; i <= 3; ++i) {
        const auto name = QStringLiteral("/%1.png").arg(i);
        QVERIFY(writeTile(a + name, size, qRgb(50, 100, 120)));
        QVERIFY(writeTile(b + name, i == 2 ? QSize(300, 240) : size, qRgb(70, 120, 100)));
    }
    profile.view.scrollWithCursor = false;
    profile.view.zoomOnChange = qvEnums::RestoreFit;
    profile.comparison = {a, b, false, Scale::Half};
    const auto listing = FolderComparison::scan(profile.comparison);
    QVERIFY(listing);
    pages->compareFolders(*listing);
    const auto &row = view->pages();
    QTRY_VERIFY(row.size() == 2 && !pages->comparisonPending());
    QVERIFY(toggle->isVisible() && toggle->isEnabled() && !toggle->isChecked());
    action("actionZoom200")->trigger();
    auto *bar = view->horizontalScrollBar();
    QTRY_VERIFY(bar->maximum() > 100);
    bar->setValue(75);
    const auto *leftItem = row[0].pixmapItem();
    const auto rightKey = row[1].image().pixels.cacheKey();
    menu->popup(window->pos());
    QTRY_VERIFY(menu->isVisible());
    const auto hit = menu->actionGeometry(toggle);
    QVERIFY(!hit.isEmpty());
    QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, hit.center());
    QTRY_VERIFY(row.size() == 3 && !pages->comparisonPending());
    QVERIFY(toggle->isChecked() && profile.comparison.difference);
    QCOMPARE(row[2].image().pixels.pixel(0, 0), qRgb(138, 138, 118));
    const auto differenceKey = row[2].image().pixels.cacheKey();
    toggle->trigger();
    QCOMPARE(row.size(), 2);
    QVERIFY(!profile.comparison.difference);
    toggle->trigger();
    QCOMPARE(row.size(), 3);
    QCOMPARE(row[2].image().pixels.cacheKey(), differenceKey);
    QCOMPARE(pages->currentPage(), 0);
    QCOMPARE(row[0].pixmapItem(), leftItem);
    QCOMPARE(row[1].image().pixels.cacheKey(), rightKey);
    QCOMPARE(row[0].scale(), 2.0);
    QCOMPARE(bar->value(), 75);

    profile.view.dontEnlargeSmall = false;
    profile.view.fitMode = qvEnums::FitToHeight;
    view->on_fitting_triggered(true);
    QTRY_VERIFY(bar->maximum() > 100);
    bar->setValue(50);
    toggle->trigger();
    QCOMPARE(bar->value(), 50);
    toggle->trigger();
    QCOMPARE(bar->value(), 50);

    // The preference still applies to the next matching pair.
    QVERIFY(pages->nextPage());
    QTRY_VERIFY(pages->currentPage() == 1 && !pages->comparisonPending());
    QCOMPARE(row.size(), 2);
    QVERIFY(toggle->isChecked());
    toggle->trigger();
    QCOMPARE(row.size(), 2);
    QVERIFY(pages->nextPage());
    QTRY_VERIFY(pages->currentPage() == 2 && !pages->comparisonPending());
    QCOMPARE(row.size(), 2);
    toggle->trigger();
    QTRY_VERIFY(row.size() == 3 && !pages->comparisonPending());
    QCOMPARE(pages->currentPage(), 2);
    QCOMPARE(row[2].image().pixels.pixel(0, 0), qRgb(138, 138, 118));
    menu->popup(window->pos());
    QTRY_VERIFY(menu->isVisible());
    QVERIFY(menu->grab().save("comparison-context-menu.png"));
    menu->hide();
    ComparisonDialog dialog(profile.comparison, {}, window);
    auto *choice = dialog.findChild<QCheckBox *>("comparisonDifference");
    QVERIFY(choice && choice->isChecked());
    QSettings settings(folder.filePath("toggle.ini"), QSettings::IniFormat);
    profile.write(settings);
    settings.sync();
    QVERIFY(ViewerProfile::read(settings, 1920).comparison.difference);
    QVERIFY(pages->loadVolume(QFileInfo(page(1)).absolutePath()));
    QVERIFY(!toggle->isVisible());

    // Hide before the queued difference completes. Its result may be
    // cached, but must never put the third panel back on screen.
    FolderComparison comparison(*listing, ImageDecoder{}, 3);
    int displayed = 0, updates = 0;
    connect(&comparison, &FolderComparison::ready, &comparison,
            [&](int, const FolderComparison::Panels &panels) {
        displayed = int(panels.size());
        ++updates;
    });
    comparison.select(0);
    QTRY_VERIFY(comparison.cached(2));
    QCOMPARE(comparison.cached(2)->size(), 2);
    comparison.setDifferenceVisible(true);
    QVERIFY(comparison.pending());
    comparison.setDifferenceVisible(false);
    QCOMPARE(displayed, 2);
    QVERIFY(!comparison.pending());
    const int afterHide = updates;
    QTRY_VERIFY(comparison.cached(0));
    QCOMPARE(updates, afterHide);
    QCOMPARE(displayed, 2);
    comparison.setDifferenceVisible(true);
    QCOMPARE(displayed, 3);
    QTRY_VERIFY(comparison.cached(2) && comparison.cached(2)->size() == 3);
    comparison.select(2);
    QCOMPARE(displayed, 3);
    QVERIFY(!comparison.pending());
    comparison.setDifferenceVisible(false);
    QVERIFY(writeTile(b + "/3.png", size, qRgb(90, 120, 100)));
    QTRY_VERIFY(comparison.cached(2) && comparison.cached(2)->at(1).pixels.pixel(0, 0) == qRgb(90, 120, 100));
    QCOMPARE(displayed, 2);
    comparison.setDifferenceVisible(true);
    QTRY_VERIFY(comparison.cached(2) && comparison.cached(2)->size() == 3);
    QCOMPARE(comparison.cached(2)->at(2).pixels.pixel(0, 0), qRgb(148, 138, 118));
}

void ViewerTest::comparisonNavigation()
{
    auto *pages = window->findChild<PageManager *>();
    auto *slider = window->findChild<PageSlider *>();
    QVERIFY(pages && slider);
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    const auto oldSignage = profile.window.fullscreenSignage;
    const auto oldOrder = profile.files.order;
    const auto oldComparison = profile.comparison;
    const auto oldDecode = profile.decode;
    const auto oldEffect = profile.shader.effect;
    const auto restore = qScopeGuard([&] {
        if (window->isFullScreen())
            action("actionFullscreen")->trigger();
        profile.view = oldView;
        profile.window.fullscreenSignage = oldSignage;
        profile.files.order = oldOrder;
        profile.comparison = oldComparison;
        profile.decode = oldDecode;
        profile.shader.effect = oldEffect;
        action("actionFitting")->setChecked(oldView.fitting);
        pages->loadVolume(QFileInfo(page(1)).absolutePath());
    });
    profile.view.dual = profile.view.splitWide = profile.view.rightToLeft = profile.view.shuffleFolder = true;
    profile.view.fitting = profile.view.dontEnlargeSmall = profile.window.fullscreenSignage = true;
    profile.view.fitMode = qvEnums::FitToRect;
    profile.view.zoomOnChange = qvEnums::RestoreFit;
    profile.view.loopFolder = false;
    profile.files.order = qvEnums::SortByFileNameDescending;
    profile.decode.textureLimit = 64;
    profile.decode.dontShrink = false;
    profile.shader.effect = qvEnums::NearestNeighbor;
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("原稿/sub"));
    QVERIFY(folder.mkpath("processed cards"));
    const auto left = folder.filePath("原稿");
    const auto right = folder.filePath("processed cards");
    QVERIFY(writeTile(left + "/card10.png", {80, 55}, qRgb(200, 180, 90)));
    QVERIFY(writeTile(left + "/card2.png", {100, 150}, qRgb(100, 80, 70)));
    QVERIFY(writeTile(left + "/sub/extra.png", {100, 150}, qRgb(1, 2, 3)));
    QVERIFY(writeBytes(left + "/card1.txt", "skip"));
    QVERIFY(writeTile(right + "/out3.png", {100, 150}, qRgb(105, 78, 70)));
    QVERIFY(writeTile(right + "/out12.png", {160, 110}, qRgb(20, 30, 40)));
    QVERIFY(writeTile(right + "/out23.png", {90, 126}, qRgb(90, 70, 50)));
    profile.comparison = {left, right, true, Scale::Direct};
    auto listing = FolderComparison::scan(profile.comparison);
    QVERIFY(listing);
    QCOMPARE(listing->left.images, QStringList({"card2.png", "card10.png"}));
    QCOMPARE(listing->right.images, QStringList({"out3.png", "out12.png", "out23.png"}));
    QObject observer;
    QList<int> stages;
    QGraphicsPixmapItem *firstItem = nullptr;
    QRectF firstBounds;
    int firstSide = -1;
    connect(pages, &PageManager::readyForPaint, &observer, [&] {
        const auto &row = view->pages();
        if (!pages->comparing() || row.size() != 3)
            return;
        const auto loaded = std::ranges::count_if(row, [](const PageContent &p) { return !p.image().pixels.isNull(); });
        stages.append(int(loaded));
        if (loaded == 1) {
            firstSide = row[0].image().pixels.isNull() ? 1 : 0;
            firstItem = row[firstSide].pixmapItem();
            firstBounds = row[firstSide].bounds();
            QVERIFY(firstItem && !firstItem->pixmap().isNull());
            const auto point = view->mapFromScene(firstBounds.center());
            QCOMPARE(view->viewport()->grab(QRect(point, QSize(1, 1))).toImage().pixel(0, 0),
                     row[firstSide].image().pixels.pixel(0, 0));
            // A user action between paints must survive both refinements,
            // even when a genuine page turn would restore fit-to-window.
            action("actionZoom200")->trigger();
            QCOMPARE(row[firstSide].scale(), 2.0);
            firstBounds = row[firstSide].bounds();
        }
    });
    pages->compareFolders(*listing);
    QTRY_VERIFY(!stages.isEmpty() && stages.last() == 3);
    disconnect(pages, nullptr, &observer, nullptr);
    QCOMPARE(stages, QList<int>({1, 2, 3}));
    const auto &panels = view->pages();
    QCOMPARE(panels[firstSide].pixmapItem(), firstItem);
    QCOMPARE(panels[firstSide].bounds(), firstBounds);
    for (const auto &panel : panels)
        QCOMPARE(panel.scale(), 2.0);
    action("actionFitToWindow")->trigger();
    QVERIFY(profile.view.fitting);
    QVERIFY(pages->comparing() && !pages->isFolder() && !pages->isArchive());
    QCOMPARE(pages->currentPage(), 0);
    QCOMPARE(pages->navigation().shown, 1);
    QCOMPARE(slider->maximum(), 3);
    QVERIFY(slider->isEnabled());
    QVERIFY(!action("actionDualView")->isEnabled());
    QVERIFY(!action("actionShuffleFolder")->isEnabled());
    QVERIFY(!action("actionDeletePage")->isEnabled());
    QVERIFY(!action("actionThumbnailGrid")->isEnabled());
    QCOMPARE(panels.size(), 3);
    QCOMPARE(panels[0].image().pixels.size(), QSize(100, 150));
    QCOMPARE(panels[2].image().pixels.pixel(0, 0), qRgb(133, 126, 128));
    QCOMPARE(panels[0].bounds().size(), panels[2].bounds().size());
    const auto gap = panels[1].bounds().left() - panels[0].bounds().right();
    QVERIFY(gap > 0);
    QCOMPARE(panels[2].bounds().left() - panels[1].bounds().right(), gap);
    QCOMPARE(QDir::fromNativeSeparators(pages->currentPagePath()), left + "/card2.png");
    QCOMPARE(QDir::fromNativeSeparators(pages->currentPagePath(1)), right + "/out3.png");
    QVERIFY(pages->currentPagePath(2).isEmpty());
    const auto sample = [this](QPointF scenePoint) {
        return view->viewport()->grab(QRect(view->mapFromScene(scenePoint), QSize(1, 1))).toImage().pixel(0, 0);
    };
    for (const auto &panel : panels)
        QCOMPARE(sample(panel.bounds().center()), panel.image().pixels.pixel(0, 0));
    const auto margin = panels[0].bounds().topRight() + QPointF(gap / 2, 10);
    const auto color = QColor::fromRgb(sample(margin));
    QVERIFY(color == profile.view.background || color == profile.view.alternateBackground);
    QVERIFY(window->grab().save("comparison.png"));

    action("actionFullscreen")->trigger();
    QTRY_VERIFY(window->isFullScreen());
    for (int i = 0; i < 3; ++i) {
        auto *label = view->findChild<QLabel *>(QStringLiteral("fullscreenFilename%1").arg(i));
        QTRY_VERIFY(label && label->isVisible());
        QVERIFY(label->text().contains("(1/3)"));
    }
    action("actionZoomIn")->trigger();
    QCOMPARE(panels[0].scale(), panels[2].scale());
    QVERIFY(panels[0].scale() > 1);
    action("actionRotate")->trigger();
    QCOMPARE(panels[0].bounds().size(), panels[2].bounds().size());
    QVERIFY(panels[1].bounds().width() > panels[1].bounds().height());
    action("actionFullscreen")->trigger();
    QTRY_VERIFY(!window->isFullScreen());
    action("actionNextPage")->trigger();
    QTRY_VERIFY(pages->currentPage() == 1 && !pages->comparisonPending());
    QCOMPARE(panels.size(), 2);
    QCOMPARE(panels[0].scale(), panels[1].scale());
    QCOMPARE(panels[0].bounds().width() * 2, panels[1].bounds().width());
    QCOMPARE(slider->value(), 2);
    QVERIFY(panels[0].image().path.endsWith("card10.png"));
    QVERIFY(panels[1].image().path.endsWith("out12.png"));
    listing->options.difference = false;
    pages->compareFolders(*listing);
    QTRY_VERIFY(pages->currentPage() == 1 && !pages->comparisonPending());
    QCOMPARE(panels.size(), 2);
    slider->setValue(3);
    QTRY_COMPARE(pages->currentPage(), 2);
    QCOMPARE(panels.size(), 2);
    QVERIFY(panels[0].image().pixels.isNull() && panels[0].image().path.isEmpty());
    QCOMPARE(panels[0].bounds().size(), panels[1].bounds().size());
    QCOMPARE(panels[1].image().pixels.pixel(0, 0), qRgb(90, 70, 50));
    QVERIFY(!pages->nextPage());
    profile.view.loopFolder = true;
    action("actionNextPage")->trigger();
    QTRY_COMPARE(pages->currentPage(), 0);
    QCOMPARE(panels.size(), 2);
    action("actionPrevPage")->trigger();
    QTRY_COMPARE(pages->currentPage(), 2);
    pages->firstPage();
    pages->nextPage();
    pages->lastPage();
    pages->prevPage();
    QTRY_VERIFY(pages->currentPage() == 1 && !pages->comparisonPending());
    QCOMPARE(panels[1].image().pixels.pixel(0, 0), qRgb(20, 30, 40));
    view->on_slideShowChanging_triggered();
    QCOMPARE(pages->navigation().first, 2);
    QTRY_COMPARE(pages->currentPage(), 2);
    view->on_slideShowChanging_triggered();
    QTRY_COMPARE(pages->currentPage(), 0);
    QVERIFY(profile.view.dual && profile.view.shuffleFolder && profile.view.rightToLeft);
    QCOMPARE(profile.files.order, qvEnums::SortByFileNameDescending);
}

void ViewerTest::comparisonCache()
{
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("a") && folder.mkpath("b"));
    const auto left = folder.filePath("a"), right = folder.filePath("b");
    for (int i = 0; i < 12; ++i) {
        const auto file = QStringLiteral("/%1.png").arg(i);
        QVERIFY(writeTile(left + file, {72, 90}, qRgb(i, 0, 0)));
        QVERIFY(writeTile(right + file, {72, 90}, qRgb(0, i, 0)));
    }
    auto listing = FolderComparison::scan({left, right, true, Scale::Direct});
    QVERIFY(listing && listing->size() == 12);
    FolderComparison comparison(std::move(*listing), ImageDecoder{}, 5);
    QList<int> displayed;
    QList<bool> refinements;
    FolderComparison::Panels visible;
    connect(&comparison, &FolderComparison::ready, &comparison,
            [&](int index, const FolderComparison::Panels &panels, bool refinement) {
        QCOMPARE(index, comparison.requested());
        displayed.append(index);
        refinements.append(refinement);
        visible = panels;
        if (!comparison.pending()) {
            QCOMPARE(panels.size(), 3);
            QCOMPARE(panels[0].pixels.pixel(0, 0), qRgb(index, 0, 0));
            QCOMPARE(panels[1].pixels.pixel(0, 0), qRgb(0, index, 0));
            QCOMPARE(panels[2].pixels.pixel(0, 0), qRgb(128 - index, 128 + index, 128));
        }
    });
    comparison.select(0);
    QTRY_VERIFY(comparison.cached(4));
    QCOMPARE(displayed, QList<int>({0, 0, 0}));
    QCOMPARE(refinements, QList<bool>({false, true, true}));
    QVERIFY(!comparison.cached(5));

    // A prepared neighbor publishes all three panels synchronously. A
    // reversal reuses the actual decoded originals and the computed difference.
    comparison.select(4);
    QCOMPARE(displayed.last(), 4);
    QVERIFY(!comparison.pending());
    const auto saved = visible;
    QTRY_VERIFY(comparison.cached(6));
    QVERIFY(!comparison.cached(0));
    comparison.select(6);
    QCOMPARE(displayed.last(), 6);
    comparison.select(4);
    QCOMPARE(displayed.last(), 4);
    for (int panel = 0; panel < 3; ++panel)
        QCOMPARE(visible[panel].pixels.cacheKey(), saved[panel].pixels.cacheKey());

    // Supersede two reads without processing any queued completions.
    displayed.clear();
    comparison.select(11);
    comparison.select(0);
    comparison.select(8);
    QTRY_VERIFY(comparison.cached(10));
    QCOMPARE(displayed, QList<int>({8, 8, 8}));
    QVERIFY(!comparison.cached(11) && !comparison.cached(0));

    // Evict the displayed pair during its first incomplete update. Returning
    // to index zero starts a new pair rather than refining a stale panel.
    refinements.clear();
    connect(&comparison, &FolderComparison::ready, &comparison, [&] {
        if (refinements.size() == 1) {
            comparison.select(11);
            comparison.select(0);
        }
    });
    comparison.select(0);
    QTRY_VERIFY(comparison.cached(0));
    QCOMPARE(refinements, QList<bool>({false, false, true, true}));
}

void ViewerTest::comparisonLiveEdits()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    const auto restore = qScopeGuard([&] {
        profile.view = oldView;
        action("actionFitting")->setChecked(oldView.fitting);
        pages->loadVolume(QFileInfo(page(1)).absolutePath());
    });
    profile.view.zoomOnChange = qvEnums::RestoreFit;
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("a") && folder.mkpath("b"));
    const auto a = folder.filePath("a"), b = folder.filePath("b");
    const auto left = a + "/2.bmp", right = b + "/2.bmp";
    const QSize size(115, 120);
    const auto color = [](int v) { return qRgb(v, v, v); };
    QVERIFY(writeTile(left, size, color(60)));
    QVERIFY(writeTile(right, size, color(70)));
    QVERIFY(writeTile(a + "/10.bmp", size, color(100)));
    QVERIFY(writeTile(b + "/10.bmp", size, color(110)));
    const auto listing = FolderComparison::scan({a, b, true, Scale::Direct});
    QVERIFY(listing);
    pages->compareFolders(*listing);
    const auto shows = [&](int index, int l, int r) {
        const auto &row = view->pages();
        return pages->currentPage() == index && !pages->comparisonPending() && row.size() == 3
            && row[0].image().pixels.pixel(0, 0) == color(l)
            && row[1].image().pixels.pixel(0, 0) == color(r)
            && row[2].image().pixels.pixel(0, 0) == color(128 + r - l);
    };
    QTRY_VERIFY(shows(0, 60, 70));
    action("actionZoom200")->trigger();
    QTRY_COMPARE(view->pages().front().scale(), 2.0);
    const auto unchanged = view->pages()[1].image().pixels.cacheKey();
    // Same-size in-place write. No navigation or focus change should be needed.
    QVERIFY(writeTile(left, size, color(80)));
    QTRY_VERIFY_WITH_TIMEOUT(shows(0, 80, 70), 3000);
    QCOMPARE(view->pages()[1].image().pixels.cacheKey(), unchanged);
    QCOMPARE(view->pages().front().scale(), 2.0);
    for (const auto &panel : view->pages()) {
        const auto point = view->mapFromScene(panel.bounds().center());
        QCOMPARE(view->viewport()->grab(QRect(point, QSize(1, 1))).toImage().pixel(0, 0),
                 panel.image().pixels.pixel(0, 0));
    }

    // Editors often rename a temporary file over the original. Watch the
    // replacement too, including a change that removes the difference panel.
    const auto replace = [&](const QString &path, int value) -> QString {
        QSaveFile file(path);
        QImage tile(size, QImage::Format_RGB32);
        tile.fill(color(value));
        if (!file.open(QIODevice::WriteOnly))
            return "Open temporary image: " + file.errorString();
        if (!tile.save(&file, "BMP"))
            return "Write temporary image: " + file.errorString();
        if (!file.commit())
            return "Replace image: " + file.errorString();
        return {};
    };
    QCOMPARE(replace(right, 90), QString());
    QTRY_VERIFY_WITH_TIMEOUT(shows(0, 80, 90), 3000);
    QVERIFY(writeTile(right, {110, 150}, color(95)));
    QTRY_VERIFY_WITH_TIMEOUT(!pages->comparisonPending() && view->pages().size() == 2
                             && view->pages()[1].image().pixels.size() == QSize(110, 150), 3000);
    QVERIFY(writeTile(right, size, color(95)));
    QTRY_VERIFY_WITH_TIMEOUT(shows(0, 80, 95), 3000);

    // Edit a prepared neighbor and navigate before the change event is dispatched.
    const auto saved = view->pages()[2].image().pixels.cacheKey();
    QCOMPARE(replace(b + "/10.bmp", 125), QString());
    QVERIFY(pages->nextPage());
    QTRY_VERIFY_WITH_TIMEOUT(shows(1, 100, 125), 3000);
    QVERIFY(pages->prevPage());
    QTRY_VERIFY(shows(0, 80, 95));
    QCOMPARE(view->pages()[2].image().pixels.cacheKey(), saved);

    // A slow writer truncates the file before writing the new pixels.
    // Let the watcher process that intermediate state.
    QVERIFY(writeBytes(right, "BM"));
    QTest::qWait(350);
    QVERIFY(shows(0, 80, 95));
    QVERIFY(writeTile(right, size, color(105)));
    QTRY_VERIFY_WITH_TIMEOUT(shows(0, 80, 105), 3000);
    // A genuinely broken file must not leave the old result on screen
    // forever. Saving valid bytes afterwards restores the third panel.
    QVERIFY(writeBytes(right, "not an image"));
    QTRY_VERIFY_WITH_TIMEOUT(view->pages().size() == 2 && view->pages()[1].image().pixels.isNull()
                             && !view->pages()[1].image().path.isEmpty(), 3500);
    QVERIFY(writeTile(right, size, color(110)));
    QTRY_VERIFY_WITH_TIMEOUT(shows(0, 80, 110), 3000);

    // Saving while inspecting a detail must not recenter the same-size row.
    profile.view.dontEnlargeSmall = profile.view.scrollWithCursor = false;
    profile.view.fitMode = qvEnums::FitToHeight;
    view->on_fitting_triggered(true);
    auto *bar = view->horizontalScrollBar();
    QTRY_VERIFY(bar->maximum() - bar->minimum() > 100);
    const int position = bar->minimum() + 25;
    bar->setValue(position);
    const auto *item = view->pages()[0].pixmapItem();
    QVERIFY(writeTile(right, size, color(115)));
    QTRY_VERIFY_WITH_TIMEOUT(shows(0, 80, 115), 3000);
    QCOMPARE(bar->value(), position);
    QCOMPARE(view->pages()[0].pixmapItem(), item);
}

void ViewerTest::comparisonLiveFolders()
{
    auto *pages = window->findChild<PageManager *>();
    auto *slider = window->findChild<PageSlider *>();
    QVERIFY(pages && slider);
    const auto restore = qScopeGuard([&] { pages->loadVolume(QFileInfo(page(1)).absolutePath()); });
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("a") && folder.mkpath("b"));
    const auto a = folder.filePath("a"), b = folder.filePath("b");
    const auto tile = [](const QString &path, int red) {
        return writeTile(path, {90, 130}, qRgb(red, 0, 0));
    };
    QVERIFY(tile(a + "/2.png", 30) && tile(a + "/10.png", 60));
    QVERIFY(tile(b + "/2.png", 40));
    const auto listing = FolderComparison::scan({a, b, true, Scale::Direct});
    QVERIFY(listing);
    pages->compareFolders(*listing);
    pages->lastPage();
    const auto &row = view->pages();
    QTRY_VERIFY(pages->currentPage() == 1 && row.size() == 2 && !pages->comparisonPending());
    QVERIFY(row[1].image().pixels.isNull());
    QVERIFY(tile(b + "/10.png", 70));
    QTRY_VERIFY_WITH_TIMEOUT(row.size() == 3 && !pages->comparisonPending(), 3000);
    QCOMPARE(row[2].image().pixels.pixel(0, 0), qRgb(138, 128, 128));
    QVERIFY(tile(b + "/1.png", 20));
    QTRY_VERIFY_WITH_TIMEOUT(pages->size() == 3 && !pages->comparisonPending()
                             && row.size() == 3 && row[1].image().path.endsWith("/2.png"), 3000);
    QCOMPARE(pages->currentPage(), 1);
    QCOMPARE(row[2].image().pixels.pixel(0, 0), qRgb(108, 128, 128));
    QCOMPARE(slider->maximum(), 3);
    pages->lastPage();
    QTRY_VERIFY(pages->currentPage() == 2 && row.size() == 2 && row[0].image().pixels.isNull());
    QVERIFY(QFile::remove(b + "/1.png"));
    QTRY_VERIFY_WITH_TIMEOUT(pages->currentPage() == 1 && row.size() == 3 && !pages->comparisonPending(), 3000);
    QCOMPARE(slider->maximum(), 2);
    for (const auto &root : {a, b}) {
        QVERIFY(QFile::remove(root + "/2.png"));
        QVERIFY(QFile::remove(root + "/10.png"));
    }
    QTRY_VERIFY_WITH_TIMEOUT(pages->size() == 0 && row.empty(), 3000);
    QVERIFY(pages->comparing() && !pages->nextPage() && !pages->prevPage());
    QVERIFY(tile(b + "/new.png", 75));
    QTRY_VERIFY_WITH_TIMEOUT(pages->currentPage() == 0 && row.size() == 2 && !pages->comparisonPending(), 3000);
    QCOMPARE(row[1].image().pixels.pixel(0, 0), qRgb(75, 0, 0));
    QCOMPARE(slider->maximum(), 1);
}

void ViewerTest::comparisonLiveCache()
{
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("a") && folder.mkpath("b"));
    const auto a = folder.filePath("a"), b = folder.filePath("b");
    for (int i = 0; i < 4; ++i) {
        const auto name = QStringLiteral("/%1.bmp").arg(i);
        QVERIFY(writeTile(a + name, {92, 130}, qRgb(50, 60, 70)));
        QVERIFY(writeTile(b + name, {92, 130}, qRgb(60, 70, 80)));
    }
    const auto listing = FolderComparison::scan({a, b, true, Scale::Direct});
    QVERIFY(listing);
    FolderComparison comparison(*listing, ImageDecoder{}, 4);
    FolderComparison::Panels visible;
    connect(&comparison, &FolderComparison::ready, &comparison,
            [&](int, const FolderComparison::Panels &panels) { visible = panels; });
    comparison.select(1);
    QTRY_VERIFY(comparison.cached(0) && comparison.cached(3));
    const auto current = visible[2].pixels.cacheKey();
    const auto other = comparison.cached(2)->at(2).pixels.cacheKey();
    // Modify an earlier page and one ahead of us without moving or changing
    // the directory membership. Both must be ready before the next keypress.
    QVERIFY(writeTile(a + "/0.bmp", {92, 130}, qRgb(55, 60, 70)));
    QVERIFY(writeTile(b + "/3.bmp", {92, 130}, qRgb(95, 70, 80)));
    const auto updated = [&](int index, int red) {
        const auto row = comparison.cached(index);
        return row && row->size() == 3 && row->at(2).pixels.pixel(0, 0) == qRgb(red, 138, 138);
    };
    QTRY_VERIFY_WITH_TIMEOUT(updated(0, 133) && updated(3, 173), 3000);
    QCOMPARE(visible[2].pixels.cacheKey(), current);
    QCOMPARE(comparison.cached(2)->at(2).pixels.cacheKey(), other);
    comparison.select(3);
    QCOMPARE(visible[2].pixels.pixel(0, 0), qRgb(173, 138, 138));
    comparison.select(0);
    QCOMPARE(visible[2].pixels.pixel(0, 0), qRgb(133, 138, 138));
}

void ViewerTest::comparisonLifetime()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("original"));
    QVERIFY(folder.mkpath("edited"));
    const auto left = folder.filePath("original");
    const auto right = folder.filePath("edited");
    QVERIFY(writeBytes(left + "/bad.png", "incomplete"));
    QVERIFY(writeTile(right + "/ok.png", {100, 160}, qRgb(100, 100, 100)));
    const auto listing = FolderComparison::scan({left, right, true, Scale::Direct});
    QVERIFY(listing && listing->size() == 1);
    const auto history = qApp->profile().history.items;
    pages->compareFolders(*listing);
    QTRY_VERIFY(pages->currentPageCount() == 2 && !pages->comparisonPending());
    QVERIFY(view->pages().front().image().pixels.isNull());
    QCOMPARE(view->pages().front().bounds().size(), view->pages().back().bounds().size());
    QCOMPARE(qApp->profile().history.items, history);
    QVERIFY(QFile::copy("fixtures/animation/cycle.gif", left + "/z.gif"));
    QVERIFY(QFile::copy("fixtures/animation/cycle.gif", right + "/z.gif"));
    auto updated = FolderComparison::scan(listing->options);
    QVERIFY(updated && updated->size() == 2);
    pages->compareFolders(std::move(*updated));
    pages->lastPage();
    QTRY_VERIFY(pages->currentPageCount() == 3 && !pages->comparisonPending());
    QVERIFY(pages->currentPageContent().first().animation.isNull());
    QCOMPARE(pages->currentPageContent().first().pixels.size(), QSize(2, 2));
    QCOMPARE(pages->currentPageContent().last().pixels.pixel(0, 0), qRgb(128, 128, 128));
    // Supersede an active read before its completion callback can run.
    pages->compareFolders(*listing);
    window->loadVolumeWithAssoc(right + "/ok.png");
    QTRY_VERIFY(!pages->comparing() && !pages->openingImage() && pages->isFolder());
    QTRY_COMPARE(pages->currentPageCount(), 1);
    QCOMPARE(pages->currentPageName(), QString("ok.png"));
    QVERIFY(action("actionDualView")->isEnabled());
    QVERIFY(action("actionDeletePage")->isEnabled());
    QVERIFY(action("actionThumbnailGrid")->isEnabled());
    pages->compareFolders(*listing);
    QVERIFY(pages->loadVolume(QFileInfo(page(1)).absolutePath()));
    QVERIFY(!pages->comparing() && pages->isFolder());
    QTRY_VERIFY(pages->size() > 1);
}
