#include "tst_viewer.h"
#include "comparisondialog.h"
#include "pageslider.h"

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
    QCOMPARE(listing->left, QStringList({"card2.png", "card10.png"}));
    QCOMPARE(listing->right, QStringList({"out3.png", "out12.png", "out23.png"}));
    pages->compareFolders(*listing);
    QTRY_COMPARE(pages->currentPageCount(), 3);
    const auto &panels = view->pages();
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
    QTRY_COMPARE(pages->currentPage(), 1);
    QCOMPARE(panels.size(), 2);
    QCOMPARE(panels[0].scale(), panels[1].scale());
    QCOMPARE(panels[0].bounds().width() * 2, panels[1].bounds().width());
    QCOMPARE(slider->value(), 2);
    QVERIFY(panels[0].image().path.endsWith("card10.png"));
    QVERIFY(panels[1].image().path.endsWith("out12.png"));
    listing->options.difference = false;
    pages->compareFolders(*listing);
    QTRY_COMPARE(pages->currentPage(), 1);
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
    QTRY_COMPARE(pages->currentPage(), 1);
    QCOMPARE(panels[1].image().pixels.pixel(0, 0), qRgb(20, 30, 40));
    view->on_slideShowChanging_triggered();
    QCOMPARE(pages->navigation().first, 2);
    QTRY_COMPARE(pages->currentPage(), 2);
    view->on_slideShowChanging_triggered();
    QTRY_COMPARE(pages->currentPage(), 0);
    QVERIFY(profile.view.dual && profile.view.shuffleFolder && profile.view.rightToLeft);
    QCOMPARE(profile.files.order, qvEnums::SortByFileNameDescending);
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
    QTRY_COMPARE(pages->currentPageCount(), 2);
    QVERIFY(view->pages().front().image().pixels.isNull());
    QCOMPARE(view->pages().front().bounds().size(), view->pages().back().bounds().size());
    QCOMPARE(qApp->profile().history.items, history);
    QVERIFY(QFile::copy("fixtures/animation/cycle.gif", left + "/z.gif"));
    QVERIFY(QFile::copy("fixtures/animation/cycle.gif", right + "/z.gif"));
    auto updated = FolderComparison::scan(listing->options);
    QVERIFY(updated && updated->size() == 2);
    pages->compareFolders(std::move(*updated));
    pages->lastPage();
    QTRY_COMPARE(pages->currentPageCount(), 3);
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
