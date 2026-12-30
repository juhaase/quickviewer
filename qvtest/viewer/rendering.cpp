#include "tst_viewer.h"
#include "qzimg.h"
#include "reduction.h"
#include "volumemanagerbuilder.h"
#ifdef QV_WITH_D3D11
#include "gpu.h"
#endif
#include <utility>

using namespace ViewerFixtures;

void ViewerTest::lateResizeResult()
{
    FittedRaster cache;
    const FittedRaster::Key older{1, {12, 8}, qvEnums::CpuBicubic};
    const FittedRaster::Key newer{2, {12, 8}, qvEnums::CpuBicubic};
    QImage first(older.target, QImage::Format_RGB32);
    QImage second(newer.target, QImage::Format_RGB32);
    first.fill(Qt::red);
    second.fill(Qt::blue);

    QVERIFY(cache.prepare(older));
    QVERIFY(cache.prepare(newer));
    cache.finish(newer, second);
    cache.finish(older, first);
    QVERIFY(!cache.prepare(newer));
    QCOMPARE(cache.pixels(), second);

    auto changed = newer;
    changed.effect = qvEnums::CpuSpline36;
    QVERIFY(cache.prepare(changed));
    QVERIFY(cache.pixels().isNull());
    cache.finish(changed, {});
    QVERIFY(!cache.prepare(changed)); // Do not retry a failing filter every paint.
    changed.target.rwidth() += 1;
    QVERIFY(cache.prepare(changed));

    // A previous page fit may complete after the user unchecks the toggle.
    const RasterFilter on{qvEnums::CpuLanczos3}, off{on.effect, false};
    const QSize zoom = first.size() * 2;
    for (bool enabled : {false, true}) {
        const RasterFilter radial{qvEnums::CpuEwaLanczosSharp, enabled};
        QVERIFY(FittedRaster::keyFor(first, zoom, radial).sigmoid);
        QVERIFY(!FittedRaster::keyFor(first, first.size() / 2, radial).sigmoid);
    }
    ImageContent page(first, "small", first.size(), 0);
    QVERIFY(page.prefit(zoom, on));
    const auto pending = page.fitted.key();
    QVERIFY(pending.sigmoid);
    const auto plain = FittedRaster::keyFor(first, zoom, off);
    QVERIFY(!plain.sigmoid);
    QVERIFY(page.fitted.prepare(plain));
    page.fitted.finish(pending, second);
    QVERIFY(page.fitted.pixels().isNull());
    for (const auto size : {first.size(), first.size() / 2})
        QCOMPARE(FittedRaster::keyFor(first, size, on), FittedRaster::keyFor(first, size, off));
    QCOMPARE(FittedRaster::keyFor(first, zoom, {qvEnums::CpuMks2021}),
             FittedRaster::keyFor(first, zoom, {qvEnums::CpuMks2021, false}));
}

void ViewerTest::progressiveResize()
{
    QImage original(2400, 1440, QImage::Format_RGB32);
    original.fill(Qt::cyan);
    QPainter painter(&original);
    painter.fillRect(20, 10, 620, 334, Qt::darkMagenta);
    painter.end();
    QGraphicsScene scene;
    PageContent page(scene, ImageContent(original, "photo", original.size(), 0));
    PageLayout layout{{800, 480}, qvEnums::FitToRect, 1, 1, false, false, false, false};
    QSignalSpy finished(&page, &PageContent::resizeFinished);
    page.setPageLayout(layout, 0, 0, {qvEnums::CpuMks2021}, {});
    QVERIFY(page.image().fitted.pixels().isNull());
    QCOMPARE(page.pixmapItem()->pixmap().size(), original.size());
    // Change the key while the first result is still in flight. Its
    // completion must never replace a newer request, even momentarily.
    layout.viewport = {600, 360};
    page.setPageLayout(layout, 0, 0, {qvEnums::CpuSpline16}, {});
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 10000);
    QVERIFY(page.image().fitted.pixels().isNull());
    page.setPageLayout(layout, 0, 0, {qvEnums::CpuSpline16}, {});
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 2, 10000);
    page.setPageLayout(layout, 0, 0, {qvEnums::CpuSpline16}, {});
    QCOMPARE(page.pixmapItem()->pixmap().size(), layout.viewport);
    QCOMPARE(page.image().fitted.pixels(),
             FittedRaster::scale(original, {original.cacheKey(), layout.viewport, qvEnums::CpuSpline16}));
}

void ViewerTest::ewaPreview()
{
    QImage small(320, 240, QImage::Format_RGB32);
    small.fill(Qt::blue);
    QGraphicsScene scene;
    PageContent page(scene, ImageContent(small, "thumbnail", small.size(), 0));
    const PageLayout layout{{640, 480}, qvEnums::FitToRect, 1, 1, false, false, false, false};
    QSignalSpy finished(&page, &PageContent::resizeFinished);
    for (auto filter : {qvEnums::CpuEwaLanczosSharp, qvEnums::CpuEwaRobidouxSharp, qvEnums::CpuEwaMitchell}) {
        page.setPageLayout(layout, 0, 0, {filter}, {});
        QCOMPARE(page.pixmapItem()->pixmap().size(), small.size());
        QVERIFY(page.image().fitted.pending());
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 10000);
        finished.clear();
        page.setPageLayout(layout, 0, 0, {filter}, {});
        QCOMPARE(page.pixmapItem()->pixmap().size(), layout.viewport);
        QCOMPARE(page.image().fitted.key().effect, filter);
    }
}

void ViewerTest::decodedBeforePrefit()
{
    auto *pool = QThreadPool::globalInstance();
    const int threads = pool->maxThreadCount();
    pool->setMaxThreadCount(1);
    auto gate = std::make_shared<QSemaphore>();
    pool->start([gate] { gate->acquire(); });
    const auto release = qScopeGuard([&] {
        gate->release();
        pool->setMaxThreadCount(threads);
    });

    auto decoder = volumeOptions().decoder;
    decoder.filter.effect = qvEnums::CpuSpline36;
    QFile file(page(0));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const PageLayout layout{{240, 360}, qvEnums::FitToRect, 1, 1, false, false, false, false};
    auto next = decoder.decode(file.fileName(), file.readAll(), layout.viewport);
    QVERIFY(!next.pixels.isNull());
    QVERIFY(next.fitted.pixels().isNull());

    QGraphicsScene scene;
    PageContent item(scene, next);
    QSignalSpy finished(&item, &PageContent::resizeFinished);
    item.setPageLayout(layout, 0, 0, decoder.filter, {});
    QCOMPARE(item.pixmapItem()->pixmap().size(), next.pixels.size());
    gate->release();
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 10000);
    QVERIFY(!item.image().fitted.pixels().isNull());
    // Another visit reuses the same completed work owned by the cache.
    PageContent revisit(scene, next);
    revisit.setPageLayout(layout, 0, 0, decoder.filter, {});
    QCOMPARE(revisit.image().fitted.pixels().cacheKey(), item.image().fitted.pixels().cacheKey());
}

static QImage reductionPattern(QImage::Format format)
{
    QImage pattern(641, 457, format);
    for (int y = 0; y < pattern.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(pattern.scanLine(y));
        for (int x = 0; x < pattern.width(); ++x) {
            const int a = format == QImage::Format_RGB32 ? 255 : (x * 19 + y * 31) & 255;
            row[x] = qRgba((x * y) & 255, (x * 43 - y * 97) & 255, x % 4 ? 255 : 0, a);
        }
    }
    return pattern;
}

void ViewerTest::folderRaster()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto pattern = reductionPattern(QImage::Format_RGB32);
    QVERIFY(pattern.save(directory.filePath("a.png")));
    QVERIFY(pattern.save(directory.filePath("b.png")));
    auto options = volumeOptions();
    options.decoder.filter.effect = qvEnums::Bilinear;
    auto volume = VolumeManagerBuilder(directory.path(), options).build(false);
    QVERIFY(volume);

    // Compare the actual scene pixels with a normal uncached Qt transform.
    // Include odd dimensions and translations in both directions.
    for (QSize viewport : {QSize(423, 331), QSize(501, 267), QSize(300, 204), QSize(131, 109)}) {
        volume->prefetch(0, Prefetch::Normal, viewport);
        QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
        const auto first = volume->getIndexedImageContent(0);
        const auto next = volume->getIndexedImageContent(1);
        QCOMPARE(next.pixels, pattern);
        QVERIFY(!first.fitted.pending());
        const PageLayout layout{viewport, qvEnums::FitToRect, 1, 1, false, false, false, false};
        auto draw = [&](ImageContent image, QSize *used) {
            QGraphicsScene scene;
            PageContent item(scene, std::move(image));
            item.setPageLayout(layout, 0, 0, {qvEnums::Bilinear}, {});
            item.pixmapItem()->setTransformationMode(Qt::SmoothTransformation);
            *used = item.pixmapItem()->pixmap().size();
            QImage frame(viewport, QImage::Format_RGB32);
            frame.fill(Qt::green);
            QPainter paint(&frame);
            paint.setRenderHint(QPainter::Antialiasing);
            scene.render(&paint, QRectF(frame.rect()), QRectF(frame.rect()));
            paint.end();
            return frame;
        };
        QSize cold, cached;
        const auto reference = draw(first, &cold);
        const auto actual = draw(next, &cached);
        QCOMPARE(cold, pattern.size());
        QCOMPARE(cached, pattern.size().scaled(viewport, Qt::KeepAspectRatio));
        QCOMPARE(actual, reference);

        QGraphicsScene scene;
        PageContent rotated(scene, next);
        rotated.setPageLayout(layout, 0, 180, {qvEnums::Bilinear}, {});
        QCOMPARE(rotated.pixmapItem()->pixmap().size(), pattern.size());
    }

    ImageContent still(pattern, "test", pattern.size(), 0);
    QVERIFY(!still.prefit({800, 600}, {qvEnums::Bilinear}));
    still.pixels = reductionPattern(QImage::Format_ARGB32);
    QVERIFY(!still.prefit({320, 240}, {qvEnums::Bilinear}));
    QVERIFY(!still.fitted.pending());
}

void ViewerTest::parallelReductions()
{
    using namespace QZimg;
    auto *pool = QThreadPool::globalInstance();
    QVERIFY(pool->waitForDone(15000));
    const auto threads = pool->maxThreadCount();
    const auto restore = qScopeGuard([&] { pool->setMaxThreadCount(threads); });
    for (const auto format : {QImage::Format_RGB32, QImage::Format_ARGB32}) {
        const auto pattern = reductionPattern(format);
        QVERIFY(parallelReduce(pattern, {123, 452}, ResizeBicubic).isNull());
        for (const auto size : {QSize(257, 187), QSize(480, 321), QSize(63, 41), QSize(640, 456)}) {
            for (const auto mode : {ResizeBicubic, ResizeSpline16, ResizeSpline36, ResizeLanczos3, ResizeMks2021}) {
                const auto reference = scaled(pattern, size, Qt::IgnoreAspectRatio, mode);
                QVERIFY(!reference.isNull());
                for (const int workers : {1, threads}) {
                    pool->setMaxThreadCount(workers);
                    QCOMPARE(parallelReduce(pattern, size, mode), reference);
                }
            }
        }
    }
}

#ifdef QV_WITH_D3D11
void ViewerTest::gpuReductions()
{
    using namespace QZimg;
    // This check deliberately starts a device even in a CPU browsing
    // session. Account for it separately from the navigation samples.
    if (!functionalOnly)
        measurements["beforeGpuCheck"] = processSample();
    // Keep this pattern below the automatic GPU threshold to obtain the
    // CPU reference from the same binary without a second public API.
    for (const auto format : {QImage::Format_RGB32, QImage::Format_ARGB32}) {
        auto pattern = reductionPattern(format);
        QVERIFY(gpu::reduce(pattern, {900, 600}, ResizeBicubic).isNull());
        const auto before = gpu::stats();
        auto *pool = QThreadPool::globalInstance();
        for (int i = 0; i < 3; ++i)
            QVERIFY(gpu::reduce(pattern, {257, 187}, ResizeBicubic).isNull());
        QVERIFY(pool->waitForDone(15000));
        if (gpu::stats().adapter.isEmpty())
            QSKIP("No Direct3D 11 hardware for comparison");
        for (const auto size : {QSize(257, 187), QSize(480, 321), QSize(63, 41), QSize(545, 385)}) {
            for (const auto mode : {ResizeBicubic, ResizeSpline16, ResizeSpline36, ResizeLanczos3, ResizeMks2021}) {
                const auto reference = scaled(pattern, size, Qt::IgnoreAspectRatio, mode);
                QVERIFY(!reference.isNull());
                QCOMPARE(gpu::reduce(pattern, size, mode), reference);
            }
            QCOMPARE(gpu::stats().uploads, before.uploads + 1);
        }

        // Exercise the new single-pass elliptical shader as well as both
        // directions of the separable MKS filter, reusing this upload.
        // The small targets also need wider sums for exact alpha.
        for (const auto size : {QSize(257, 187), QSize(887, 604), QSize(780, 330),
                                QSize(91, 74), QSize(63, 41)}) {
            for (const auto mode : {ResizeMks2021, ResizeEwaLanczosSharp, ResizeEwaRobidouxSharp, ResizeEwaMitchell}) {
                const auto reference = scaled(pattern, size, Qt::IgnoreAspectRatio, mode);
                QCOMPARE(reference.size(), size);
                QCOMPARE(gpu::reduce(pattern, size, mode), reference);
            }
        }
        QCOMPARE(gpu::stats().uploads, before.uploads + 1);
        // Reuse both the source texture and the geometry across curve changes.
        for (auto mode : {ResizeLanczos3, ResizeEwaLanczosSharp, ResizeEwaRobidouxSharp, ResizeEwaMitchell}) {
            const QSize size(887, 604);
            const auto cpu = scaled(pattern, size, Qt::IgnoreAspectRatio, mode, true);
            const auto gpuImage = gpu::reduce(pattern, size, mode, true);
            QCOMPARE(cpu.size(), size);
            QCOMPARE(gpuImage.size(), size);
            for (auto rect : {QRect(0, 0, 307, 211), QRect(67, 45, 217, 153),
                              QRect(123, 242, 1, 180), QRect(580, 393, 307, 211)})
                QCOMPARE(gpu::reduce(pattern, size, mode, true, rect), gpuImage.copy(rect));
            int worst = 0;
            for (int y = 0; y < size.height(); ++y) {
                for (int x = 0; x < size.width(); ++x) {
                    const auto a = qPremultiply(cpu.pixel(x, y));
                    const auto b = qPremultiply(gpuImage.pixel(x, y));
                    for (int shift : {0, 8, 16, 24})
                        worst = std::max(worst, std::abs(int((a >> shift) & 255) - int((b >> shift) & 255)));
                }
            }
            QVERIFY2(worst <= 2, qPrintable(QString("mode %1 max error %2").arg(mode).arg(worst)));
            if (isEwa(mode))
                QCOMPARE(gpu::reduce(pattern, size, mode), scaled(pattern, size, Qt::IgnoreAspectRatio, mode));
            QCOMPARE(gpu::stats().uploads, before.uploads + 1);
        }
        pattern.fill(Qt::cyan);
        for (int i = 0; i < 3; ++i)
            QVERIFY(gpu::reduce(pattern, {257, 187}, ResizeBicubic).isNull());
        QVERIFY(pool->waitForDone(15000));
        QCOMPARE(gpu::reduce(pattern, {257, 187}, ResizeBicubic),
                 scaled(pattern, {257, 187}, Qt::IgnoreAspectRatio, ResizeBicubic));
        QCOMPARE(gpu::stats().uploads, before.uploads + 2);
        // The warm device accepts a fresh EWA page immediately. Switch
        // back to a two-pass filter without uploading its pixels again.
        const auto next = reductionPattern(format).copy(0, 0, 530, 388);
        const QSize zoom(795, 582); // 3:2, including clipped phases at the edges.
        for (auto mode : {ResizeEwaLanczosSharp, ResizeEwaRobidouxSharp, ResizeEwaMitchell, ResizeMks2021}) {
            QCOMPARE(gpu::reduce(next, zoom, mode), scaled(next, zoom, Qt::IgnoreAspectRatio, mode));
            QCOMPARE(gpu::stats().uploads, before.uploads + 3);
        }
    }
    if (!functionalOnly)
        measurements["afterGpuCheck"] = processSample();
    const auto stats = gpu::stats();
    qInfo() << stats.adapter << stats.frames << "completed GPU reductions";
}
#endif

void ViewerTest::viewportPans()
{
    const QSize viewport(308, 217);
    for (auto effect : {qvEnums::CpuBicubic, qvEnums::CpuLanczos3, qvEnums::CpuArea,
                        qvEnums::CpuEwaLanczosSharp, qvEnums::CpuEwaRobidouxSharp, qvEnums::CpuEwaMitchell}) {
        const auto src = reductionPattern(QImage::Format_RGB32);
        const auto target = src.size() * 2;
        QGraphicsScene scene;
        PageContent page(scene, ImageContent(src, "window", src.size(), 0));
        const PageLayout layout{viewport, qvEnums::NoFitting, 2, 1, false, false, false, false};
        const auto place = [&](int angle) { page.setPageLayout(layout, 0, angle, {effect}, {}); };
        place(0);
        QTRY_VERIFY_WITH_TIMEOUT(!page.image().fitted.pixels().isNull(), 10000);
        // A cold full resize can choose the CPU before the first upload.
        // Compare on the same backend after the window has loaded the source.
        const auto fullKey = FittedRaster::keyFor(src, target, {effect});
        const auto expected = FittedRaster::scale(src, fullKey);
        QCOMPARE(expected.size(), target);
        const auto &fit = page.image().fitted;
        QVERIFY(!fit.key().window.isEmpty());
        QCOMPARE(fit.pixels().size(), fit.key().window.size());
        QCOMPARE(fit.pixels(), expected.copy(fit.key().window));
        for (int angle : {0, 90}) {
            place(angle);
            const auto reference = angle ? expected.transformed(QTransform().rotate(angle)) : expected;
            QCOMPARE(page.bounds().size().toSize(), reference.size());
            const QPoint corner(reference.width() - viewport.width(), reference.height() - viewport.height());
            for (auto pos : {corner / 2, corner / 2 + QPoint(40, 4), corner / 2 + QPoint(85, 67),
                             corner / 2, QPoint(), QPoint(1, 0), QPoint(0, corner.y()), corner,
                             QPoint(corner.x(), 0), QPoint(130, 73), QPoint(185, 143), QPoint(130, 73)}) {
                QImage drawn(viewport, QImage::Format_RGB32);
                drawn.fill(Qt::magenta);
                QPainter painter(&drawn);
                scene.render(&painter, QRectF({}, QSizeF(viewport)), QRectF(pos, viewport));
                painter.end();
                QVERIFY2(drawn == reference.copy(QRect(pos, viewport)),
                         qPrintable(QString("filter %1 angle %2 at %3,%4")
                                    .arg(int(effect)).arg(angle).arg(pos.x()).arg(pos.y())));
            }
        }
    }
}

void ViewerTest::fittedImage_data()
{
    QTest::addColumn<bool>("replace");
    QTest::newRow("reuse") << false;
    QTest::newRow("changed-source") << true;
}

void ViewerTest::fittedImage()
{
    QFETCH(bool, replace);
    QGraphicsScene scene;
    QImage source(160, 120, QImage::Format_RGB32);
    source.fill(Qt::red);
    ImageContent image(source, "test", source.size(), 0);
    const PageLayout layout{{80, 60}, qvEnums::FitToRect, 1, 1, false, false, false, false};
    QVERIFY(image.fitted.prepare({source.cacheKey(), layout.viewport, qvEnums::CpuBicubic}));
    image.fitted.resize(source);
    QCOMPARE(image.fitted.pixels().size(), layout.viewport);
    const auto prefetched = image.fitted.pixels().cacheKey();
    if (replace)
        image.pixels.fill(Qt::blue);
    PageContent page(scene, std::move(image));
    page.setPageLayout(layout, 0, 0, {qvEnums::CpuBicubic}, {});
    const auto &raster = page.image().fitted.pixels();
    QCOMPARE(raster.pixelColor(20, 20), replace ? QColor(Qt::blue) : QColor(Qt::red));
    QCOMPARE(raster.cacheKey() != prefetched, replace);
}

void ViewerTest::fitPageUpdates()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    const auto oldEffect = profile.shader.effect;
    const auto restore = qScopeGuard([&] {
        profile.view = oldView;
        profile.shader.effect = oldEffect;
        action("actionFitting")->setChecked(oldView.fitting);
        view->readyForPaint();
    });
    profile.view.dual = false;
    profile.view.fitting = true;
    profile.view.fitMode = qvEnums::FitToRect;
    profile.view.dontEnlargeSmall = true;
    profile.view.splitWide = false;
    profile.shader.effect = qvEnums::NearestNeighbor;
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    QImage tile(180, 321, QImage::Format_RGB32);
    tile.fill(Qt::cyan);
    QVERIFY(tile.save(folder.filePath("one.png")));
    tile.fill(Qt::yellow);
    QVERIFY(tile.save(folder.filePath("two.png")));
    QSignalSpy ready(pages, &PageManager::pageChanged);
    QVERIFY(pages->loadVolume(folder.path()));
    QTRY_VERIFY(!ready.isEmpty());
    QTRY_COMPARE(center(), QColor(Qt::cyan));
    QCoreApplication::processEvents();

    struct Damage final : QObject {
        QRegion area;
        bool eventFilter(QObject *, QEvent *event) override
        {
            if (event->type() == QEvent::Paint && area.isEmpty())
                area = static_cast<QPaintEvent *>(event)->region();
            return false;
        }
    } damage;
    auto *surface = view->viewport();
    surface->installEventFilter(&damage);
    QVERIFY(pages->nextPage());
    QTRY_VERIFY(!damage.area.isEmpty());
    surface->removeEventFilter(&damage);
    QCOMPARE(center(), QColor(Qt::yellow));
    QVERIFY(damage.area.contains(surface->rect().center()));
    // This small page occupies under a tenth of the viewport. Allow
    // extra coverage for Qt's antialiasing border and rounding.
    const auto dirty = damage.area.boundingRect();
    QVERIFY2(dirty.width() * dirty.height() < surface->width() * surface->height() / 4,
             "Equal-size fitted pages should leave untouched margins out of the paint");
    view->on_scaleUp_triggered();
    QCOMPARE(view->viewportUpdateMode(), QGraphicsView::FullViewportUpdate);
}

void ViewerTest::fitPageMargins()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    const auto oldEffect = profile.shader.effect;
    const auto oldCache = view->cacheMode();
    const auto restore = qScopeGuard([&] {
        profile.view = oldView;
        profile.shader.effect = oldEffect;
        view->setCacheMode(oldCache);
        view->resetBackgroundColor();
        view->readyForPaint();
    });
    profile.view.dual = false;
    profile.view.fitting = true;
    profile.view.fitMode = qvEnums::FitToRect;
    profile.view.dontEnlargeSmall = true;
    profile.shader.effect = qvEnums::NearestNeighbor;
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    int n = 0;
    for (auto size : {QSize(221, 467), QSize(915, 173), QSize(1, 3), QSize(1503, 1047)}) {
        QImage tile(size, QImage::Format_RGB32);
        tile.fill(Qt::cyan);
        QVERIFY(tile.save(folder.filePath(QString::number(++n) + ".png")));
    }
    QImage alpha(411, 205, QImage::Format_ARGB32_Premultiplied);
    alpha.fill(QColor(192, 0, 7, 120));
    QVERIFY(alpha.save(folder.filePath("alpha.png")));
    QVERIFY(pages->loadVolume(folder.path()));
    QCOMPARE(pages->size(), 5);
    for (bool checkered : {true, false}) {
        profile.view.checkered = checkered;
        view->resetBackgroundColor();
        for (int i = 0; i < pages->size(); ++i) {
            QVERIFY(pages->selectPage(i));
            QTRY_COMPARE(view->pages().front().image().pixels.size(), i == 4 ? alpha.size()
                            : QImageReader(folder.filePath(QString::number(i + 1) + ".png")).size());
            auto *surface = view->viewport();
            const auto result = surface->grab().toImage();
            // The background cache must contain a complete brush under the
            // page. Use that Qt path as the pixel reference for every edge.
            view->setCacheMode(QGraphicsView::CacheBackground);
            const auto full = surface->grab().toImage();
            view->setCacheMode(QGraphicsView::CacheNone);
            QCOMPARE(result, full);
        }
    }
}

void ViewerTest::fullscreenCaption()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    const auto oldShader = profile.shader;
    const auto oldSignage = profile.window.fullscreenSignage;
    const auto restore = qScopeGuard([&] {
        view->setWillFullscreen(false);
        profile.view = oldView;
        profile.shader = oldShader;
        profile.window.fullscreenSignage = oldSignage;
        view->readyForPaint();
    });
    profile.view.dual = false;
    profile.view.scrollWithCursor = false;
    profile.view.fitting = true;
    profile.view.fitMode = qvEnums::FitToRect;
    profile.shader.effect = qvEnums::NearestNeighbor;
    profile.window.fullscreenSignage = true;
    view->setWillFullscreen(true);
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    QImage solid(1600, 1200, QImage::Format_RGB32);
    solid.fill(Qt::black);
    QVERIFY(solid.save(folder.filePath("first.png")));
    QVERIFY(solid.save(folder.filePath("second.png")));
    QVERIFY(pages->loadVolume(folder.path()));
    QTRY_COMPARE(pages->size(), 2);
    auto *label = view->findChild<QLabel *>("fullscreenFilename0");
    QVERIFY(label && label->isVisible());
    QVERIFY(label->text().endsWith("first.png (1/2)"));
    QVERIFY(label->testAttribute(Qt::WA_TransparentForMouseEvents));
    const auto corner = label->geometry();
    QCOMPARE(corner.topLeft(), view->viewport()->pos());
    const auto before = view->grab(corner).toImage();
    for (int i = 0; i < 4; ++i)
        view->on_scaleUp_triggered();
    for (auto *bar : {view->horizontalScrollBar(), view->verticalScrollBar()}) {
        QVERIFY(bar->maximum() > 0);
        bar->setValue(bar->maximum());
    }
    QCOMPARE(label->geometry(), corner);
    QCOMPARE(view->grab(corner).toImage(), before);
    QVERIFY(pages->nextPage());
    QTRY_VERIFY(label->text().endsWith("second.png (2/2)"));
    profile.view.dual = true;
    profile.view.wideAlone = false;
    profile.view.coverAlone = false;
    profile.view.rightToLeft = true;
    pages->firstPage();
    QTRY_COMPARE(pages->currentPageCount(), 2);
    auto *other = view->findChild<QLabel *>("fullscreenFilename1");
    QVERIFY(other && other->isVisible());
    QCOMPARE(label->geometry().right(), view->viewport()->geometry().right());
    QCOMPARE(other->pos(), view->viewport()->pos());
    QVERIFY(!label->geometry().intersects(other->geometry()));
    view->onActionShowFullscreenSignage_triggered(false);
    QVERIFY(!label->isVisible() && !other->isVisible());
}

void ViewerTest::pageCaptions_data()
{
    QTest::addColumn<QString>("format");
    QTest::addColumn<bool>("rtl");
    QTest::newRow("literal") << QString("%p %x %") << false;
    QTest::newRow("spread") << QString("%n %Q%2 | %Q%2ignored") << false;
    QTest::newRow("reverse") << QString("%n %Q%2 | %Q%2ignored") << true;
    QTest::newRow("status") << QString("title %n") << false;
}

void ViewerTest::pageCaptions()
{
    QFETCH(QString, format);
    QFETCH(bool, rtl);
    auto *pages = window->findChild<PageManager *>();
    auto *status = action("actionShowStatusBar");
    QVERIFY(pages && status);
    auto &profile = qApp->profile();
    const auto oldWindow = profile.window;
    const auto oldView = profile.view;
    const bool disabled = profile.files.disableHistory;
    const auto restore = qScopeGuard([&] {
        if (status->isChecked() != oldWindow.showStatusBar)
            status->trigger();
        profile.window = oldWindow;
        profile.view = oldView;
        profile.files.disableHistory = disabled;
    });
    if (!status->isChecked())
        status->trigger();
    profile.files.disableHistory = true;
    profile.view.dual = true;
    profile.view.rightToLeft = rtl;
    profile.view.coverAlone = false;
    profile.window.titleFormat = format;
    profile.window.statusFormat = "status %n";

    const QDir folder(liveFolders.filePath(QString("caption-") + QTest::currentDataTag()));
    QVERIFY(liveFolders.isValid() && folder.mkpath("."));
    const bool literal = format.startsWith("%p");
    const auto left = folder.filePath(literal ? "a%1.png" : "a.png");
    const auto right = folder.filePath("b.png");
    QVERIFY(QFile::copy(page(1), left));
    QVERIFY(QFile::copy(page(2), right));
    QVERIFY(pages->loadVolume(folder.path()));
    QCOMPARE(pages->currentPageCount(), 2);
    const auto suffix = " - " + qApp->applicationName();
    if (literal) {
        QTRY_COMPARE(window->windowTitle(), "a%1.png %x %" + suffix);
    } else if (format.contains("%Q")) {
        const auto paths = (rtl ? right : left) + " | " + (rtl ? left : right);
        QTRY_COMPARE(window->windowTitle(), "1-2/2 " + QDir::toNativeSeparators(paths) + suffix);
    } else {
        QTRY_COMPARE(window->windowTitle(), "title 1-2/2" + suffix);
        status->trigger();
        QCOMPARE(window->windowTitle(), "status 1-2/2" + suffix);
        QVERIFY(pages->selectPage(1));
        QTRY_COMPARE(window->windowTitle(), "status 2/2" + suffix);
        status->trigger();
        QCOMPARE(window->windowTitle(), "title 2/2" + suffix);
    }
}

void ViewerTest::largePage_data()
{
    QTest::addColumn<QSize>("original");
    QTest::addColumn<QString>("format");
    QTest::addColumn<bool>("keep");
    QTest::newRow("portrait") << QSize(3000, 4484) << QString("jpg") << false;
    QTest::newRow("landscape") << QSize(7360, 4700) << QString("jpg") << false;
    QTest::newRow("odd-edges") << QSize(1031, 2075) << QString("png") << false;
    QTest::newRow("full") << QSize(2049, 1025) << QString("jpg") << true;
}

void ViewerTest::largePage()
{
    QFETCH(QSize, original);
    QFETCH(QString, format);
    QFETCH(bool, keep);
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    const QDir folder(liveFolders.filePath(QString("large-") + QTest::currentDataTag()));
    QVERIFY(folder.mkpath("."));
    const auto file = folder.filePath("first." + format);
    {
        QImage source(original, QImage::Format_RGB32);
        QVERIFY(!source.isNull());
        source.fill(Qt::green);
        QPainter painter(&source);
        painter.fillRect(source.width() - 3, 0, 3, source.height(), Qt::red);
        painter.fillRect(0, source.height() - 1, source.width(), 1, Qt::blue);
        painter.end();
        QVERIFY(source.save(file));
    }
    const auto initialSize = window->size();
    const int limit = qApp->profile().decode.textureLimit;
    const auto shrink = qApp->profile().decode.dontShrink;
    const auto effect = qApp->profile().shader.effect;
    const bool follow = qApp->profile().view.scrollWithCursor;
    const auto restore = qScopeGuard([&] {
        qApp->profile().decode.textureLimit = limit;
        window->resize(initialSize);
        qApp->profile().decode.dontShrink = shrink;
        qApp->profile().view.scrollWithCursor = follow;
        if (!qApp->profile().view.fitting)
            action("actionFitting")->trigger();
        qApp->profile().shader.effect = effect;
    });
    window->resize(original.width() == 7360 ? QSize(1600, 900) : QSize(800, 620));
    qApp->profile().decode.textureLimit = 1024;
    qApp->profile().decode.dontShrink = keep;
    qApp->profile().view.scrollWithCursor = false;
    qApp->profile().shader.effect = qvEnums::Bilinear;
    QVERIFY(manager->loadVolume(file, false));
    QTRY_VERIFY(view->pages().size() == 1 && view->pages().front().image().originalSize == original);
    auto &page = view->pages().front();
    const auto &decoded = page.image().pixels;
    QVERIFY(!decoded.isNull());
    if (keep)
        QCOMPARE(decoded.size(), original);
    else
        QVERIFY(decoded.width() <= 1024 && decoded.height() <= 1024);
    if (format == "png") {
        QVERIFY(decoded.pixelColor(decoded.width() - 1, 0).red() > 100);
        QVERIFY(decoded.pixelColor(0, decoded.height() - 1).blue() > 40);
    }
    for (auto filter : {qvEnums::Bilinear, qvEnums::NearestNeighbor, qvEnums::CpuBicubic,
                        qvEnums::CpuMks2021, qvEnums::CpuEwaLanczosSharp, qvEnums::CpuEwaRobidouxSharp,
                        qvEnums::CpuEwaMitchell,
                        qvEnums::CpuArea, qvEnums::BilinearAndCpuBicubic}) {
        qApp->profile().shader.effect = filter;
        view->readyForPaint();
        const auto fit = original.scaled(view->viewport()->size(), Qt::KeepAspectRatio);
        if (filter == qvEnums::BilinearAndCpuBicubic)
            QTRY_COMPARE(page.image().fitted.pixels().size(), fit);
        const auto bounds = page.bounds();
        QCOMPARE(bounds.size().toSize(), fit);
        const auto middle = view->mapToScene(view->viewport()->rect().center());
        QVERIFY(QLineF(middle, bounds.center()).length() <= 2);
        QVERIFY(qAbs(page.scale() - qreal(fit.width()) / original.width()) < 0.001);
        QVERIFY(center().green() > 240);
    }
    qApp->profile().shader.effect = qvEnums::Bilinear;
    for (int i = 0; i < 10 && (qApp->profile().view.fitting || page.scale() < 1); ++i)
        action("actionZoomIn")->trigger();
    QCOMPARE(page.scale(), 1.0);
    QTRY_COMPARE(page.bounds().size().toSize(), original);
    QCOMPARE(view->sceneRect().size().toSize(), original);
    QCOMPARE(view->horizontalScrollBar()->maximum(), original.width() - view->viewport()->width());
    QCOMPARE(view->verticalScrollBar()->maximum(), original.height() - view->viewport()->height());
    action("actionRotate")->trigger();
    QTRY_COMPARE(page.bounds().size().toSize(), original.transposed());
    QCOMPARE(page.bounds().topLeft().toPoint(), QPoint());
}

void ViewerTest::resizeAspect()
{
    QImage wide(320, 40, QImage::Format_RGB32);
    wide.fill(Qt::cyan);
    wide.setColorSpace(QColorSpace::SRgb);
    const auto resized = QZimg::scaled(wide, {160, 90}, Qt::KeepAspectRatio, QZimg::ResizeMks2021);
    QCOMPARE(resized.size(), QSize(160, 20));
    QCOMPARE(resized.colorSpace(), wide.colorSpace());
    for (int y = 0; y < resized.height(); ++y)
        for (int x = 0; x < resized.width(); ++x)
            QCOMPARE(qAlpha(reinterpret_cast<const QRgb *>(resized.constScanLine(y))[x]), 255);
}

void ViewerTest::viewportDimensions()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const auto initial = window->size();
    const auto restore = qScopeGuard([&] { window->resize(initial); });
    const auto before = view->viewport()->size();
    QCOMPARE(pages->viewportSize(), before);
    window->resize(initial + QSize(31, 47));
    QTRY_VERIFY(view->viewport()->size() != before);
    QCOMPARE(pages->viewportSize(), view->viewport()->size());
}

void ViewerTest::pagePlacement()
{
    QCOMPARE(PageLayout::zoomStep(1.0, true), 1.5);
    QCOMPARE(PageLayout::zoomStep(1.0, false), 0.75);
    QCOMPARE(PageLayout::zoomStep(0.9, true), 1.0);
    QCOMPARE(PageLayout::zoomStep(8.0, true), 8.0);
    QCOMPARE(PageLayout::zoomStep(0.1, false), 1.0 / 6);

    // A width fit starts at the top unless enlargement was suppressed.
    PageLayout width{{800, 600}, qvEnums::FitToWidth, 1, 1, false, false, false, true};
    QCOMPARE(width.place({200, 100}, 0, 0, PageLayout::Whole).visible, QRect(300, 250, 200, 100));
    QCOMPARE(width.place({200, 900}, 0, 0, PageLayout::Whole).visible, QRect(300, 0, 200, 900));
    QCOMPARE(width.place({800, 200}, 0, 0, PageLayout::Whole).visible, QRect(0, 0, 800, 200));
    QCOMPARE(width.place({1600, 400}, 0, 0, PageLayout::Whole).visible, QRect(0, 0, 800, 200));
    width.preventEnlargement = false;
    QCOMPARE(width.place({200, 100}, 0, 0, PageLayout::Whole).visible, QRect(0, 0, 800, 400));

    PageLayout layout{{801, 600}, qvEnums::FitToRect, 1, 1, true, false, false, true};
    const auto first = layout.place({200, 300}, 0, 0, PageLayout::Whole);
    QCOMPARE(first.visible, QRect(200, 150, 200, 300));
    QCOMPARE(first.scale, 1.0);
    layout.rightToLeft = true;
    QCOMPARE(layout.place({200, 300}, 0, 90, PageLayout::Whole).visible, QRect(400, 200, 300, 200));
    layout.dual = false;
    layout.viewport = {400, 800};
    layout.splitWide = true;
    const auto split = layout.place({801, 780}, 0, 0, PageLayout::Whole);
    QCOMPARE(split.part, PageLayout::FirstHalf);
    QCOMPARE(split.visible, QRect(0, 10, 400, 780));
    QCOMPARE(split.full, QRect(-400, 10, 800, 780));
}

void ViewerTest::printPlacement()
{
    using enum PageLayout::Part;
    PageLayout layout{{800, 600}, qvEnums::FitToRealSize, 1, 1, false, false, false, true, {111, 111}};
    const auto oneInch = layout.place({300, 600}, 0, 0, Whole, {300, 300});
    QCOMPARE(oneInch.visible, QRect(344, 189, 111, 222));
    QCOMPARE(oneInch.scale, 0.37);
    QVERIFY(!oneInch.printSizeUnavailable);
    // Fitting to print dimensions may require enlargement even with "keep small" on.
    QCOMPARE(layout.place({72, 72}, 0, 0, Whole, {72, 72}).full.size(), QSize(111, 111));
    // A one-DPI tag should keep its geometry without scheduling an enormous
    // CPU resize. Only the visible area needs to be painted.
    QGraphicsScene scene;
    QImage small(96, 64, QImage::Format_RGB32);
    small.fill(Qt::cyan);
    ImageContent poster(small, "poster", small.size(), 0);
    poster.printDpi = {1, 1};
    PageContent item(scene, std::move(poster));
    item.setPageLayout(layout, 0, 0, {qvEnums::CpuMks2021}, {});
    QCOMPARE(item.bounds().size().toSize(), QSize(10656, 7104));
    QVERIFY(!item.image().fitted.pending());
    QCOMPARE(item.pixmapItem()->pixmap().size(), small.size());

    layout.screenPpi = {110, 112};
    QCOMPARE(layout.place({300, 600}, 0, 90, Whole, {300, 150}).full.size(), QSize(440, 112));
    const auto missing = layout.place({1200, 1200}, 0, 0, Whole);
    QVERIFY(missing.printSizeUnavailable);
    QCOMPARE(missing.visible, QRect(0, 0, 1200, 1200));
    QCOMPARE(missing.scale, 1.0);
    QVERIFY(layout.place({300, 600}, 0, 0, Whole, {1e-10, 300}).printSizeUnavailable);
    layout.screenPpi = {};
    QVERIFY(layout.place({300, 600}, 0, 0, Whole, {300, 300}).printSizeUnavailable);

    layout.fit = qvEnums::FitToHeight;
    QCOMPARE(layout.place({300, 200}, 0, 0, Whole).full.size(), QSize(300, 200));
    layout.preventEnlargement = false;
    QCOMPARE(layout.place({300, 200}, 0, 0, Whole).full, QRect(0, 0, 900, 600));
    QCOMPARE(layout.place({300, 200}, 0, 90, Whole).full, QRect(200, 0, 400, 600));
}

void ViewerTest::smallerPageRepaintsMargins()
{
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    const auto first = folder.filePath("1.png");
    QImage large(240, 320, QImage::Format_RGB32);
    large.fill(Qt::red);
    QVERIFY(large.save(first));
    QImage small(40, 100, QImage::Format_RGB32);
    small.fill(Qt::blue);
    QVERIFY(small.save(folder.filePath("2.png")));
    window->loadVolume(first);
    QTRY_COMPARE(center(), QColor(Qt::red));
    auto *viewport = view->viewport();
    const auto edge = viewport->rect().center() + QPoint(70, 0);
    const auto sample = [&] {
        return viewport->grab(QRect(edge, QSize(1, 1))).toImage().pixelColor(0, 0);
    };
    QCOMPARE(sample(), QColor(Qt::red));

    // Check the actual repaint region before a grab can force a fresh paint.
    struct Repaint final : QObject {
        explicit Repaint(ImageView *view) : view(view) {}
        ImageView *view;
        QRegion area;
        bool eventFilter(QObject *, QEvent *event) override {
            // The folder may still be attaching. Count only a genuine
            // paint of the requested second image, never its predecessor.
            if (event->type() == QEvent::Paint && !view->pages().empty()
                && view->pages().front().image().path == "2.png")
                area |= static_cast<QPaintEvent *>(event)->region();
            return false;
        }
    } repaint(view);
    viewport->installEventFilter(&repaint);
    action("actionNextPage")->trigger();
    QTRY_VERIFY(repaint.area.contains(edge));
    QCOMPARE(center(), QColor(Qt::blue));
    const auto margin = sample();
    const auto &options = qApp->profile().view;
    QVERIFY(margin == options.background || margin == options.alternateBackground);
}

void ViewerTest::splitPagePixels()
{
    const auto initialSize = window->size();
    const auto effect = qApp->profile().shader.effect;
    const auto split = qApp->profile().view.splitWide;
    const auto rtl = qApp->profile().view.rightToLeft;
    const auto restore = qScopeGuard([&] {
        qApp->profile().shader.effect = effect;
        qApp->profile().view.splitWide = split;
        qApp->profile().view.rightToLeft = rtl;
        window->resize(initialSize);
    });
    qApp->profile().shader.effect = qvEnums::CpuMks2021;
    qApp->profile().view.splitWide = true;
    qApp->profile().view.rightToLeft = false;
    window->resize(580, 820);
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    QImage source(801, 780, QImage::Format_RGB32);
    source.fill(Qt::blue);
    QPainter painter(&source);
    painter.fillRect(0, 0, 400, 780, Qt::red);
    painter.end();
    const auto file = folder.filePath("spread.png");
    QVERIFY(source.save(file));
    window->loadVolume(file);
    QTRY_COMPARE(center(), QColor(Qt::red));
    const auto atEdge = [&](bool right) {
        const auto size = view->viewport()->size();
        return view->viewport()->grab(QRect(right ? size.width() - 3 : 2,
                                            size.height() / 2, 1, 1)).toImage().pixelColor(0, 0);
    };
    QVERIFY(atEdge(true) != QColor(Qt::blue));
    action("actionNextPage")->trigger();
    QTRY_COMPARE(center(), QColor(Qt::blue));
    QVERIFY(atEdge(false) != QColor(Qt::red));

    // Change target and filter before the first background result returns.
    qApp->profile().shader.effect = qvEnums::BilinearAndCpuBicubic;
    view->readyForPaint();
    window->resize(720, 880);
    qApp->profile().shader.effect = qvEnums::BilinearAndCpuSpline36;
    view->readyForPaint();
    auto &page = view->pages().front();
    QTRY_VERIFY(!page.image().fitted.pixels().isNull());
    QCOMPARE(page.image().fitted.key().effect, qvEnums::BilinearAndCpuSpline36);
    const auto expected = QZimg::scaled(source, page.image().fitted.pixels().size(),
                                        Qt::IgnoreAspectRatio, QZimg::ResizeSpline36);
    QCOMPARE(page.image().fitted.pixels(), expected);
    QCOMPARE(center(), QColor(Qt::blue));
    qApp->profile().view.rightToLeft = true;
    view->readyForPaint();
    QTRY_COMPARE(center(), QColor(Qt::red));
    QVERIFY(atEdge(true) != QColor(Qt::blue));
    action("actionPrevPage")->trigger();
    QTRY_COMPARE(center(), QColor(Qt::blue));
    QVERIFY(atEdge(false) != QColor(Qt::red));
}

void ViewerTest::zoomControls_data()
{
    QTest::addColumn<QString>("check");
    for (auto mode : {"center", "fit", "wheel", "percent", "elide", "height", "print", "background", "viewport", "presets"})
        QTest::newRow(mode) << QString(mode);
}

void ViewerTest::zoomControls()
{
    QFETCH(QString, check);
    const auto initialSize = window->size();
    const auto effect = qApp->profile().shader.effect;
    const bool follow = qApp->profile().view.scrollWithCursor;
    const bool keepSmall = qApp->profile().view.dontEnlargeSmall;
    const auto statusFormat = qApp->profile().window.statusFormat;
    const auto statusOn = qApp->profile().window.showStatusBar;
    const auto restore = qScopeGuard([&] {
        qApp->profile().shader.effect = effect;
        qApp->profile().view.scrollWithCursor = follow;
        qApp->profile().view.dontEnlargeSmall = keepSmall;
        qApp->profile().window.statusFormat = statusFormat;
        if (!statusOn)
            action("actionShowStatusBar")->trigger();
        if (!qApp->profile().view.fitting)
            action("actionFitting")->trigger();
        window->resize(initialSize);
    });
    if (!statusOn)
        action("actionShowStatusBar")->trigger();
    qApp->profile().view.scrollWithCursor = false;
    qApp->profile().view.dontEnlargeSmall = true;
    qApp->profile().shader.effect = qvEnums::Bilinear;
    window->resize(840, 620);
    const QString longText = QString("Long page name ").repeated(80) + " (end)";
    qApp->profile().window.statusFormat = check == "elide" ? longText : "%m";
    const auto folder = QDir(liveFolders.filePath("zoom-" + check));
    QVERIFY(folder.mkpath("."));
    const auto name = folder.filePath(check + ".png");
    const QSize original = check == "percent" ? QSize(60, 45)
                         : check == "background" ? QSize(320, 240)
                         : check == "viewport" ? QSize(640, 456) : QSize(1500, 900);
    QImage source(original, QImage::Format_RGB32);
    source.fill(Qt::cyan);
    if (check == "viewport")
        source = reductionPattern(source.format()).copy(0, 0, original.width(), original.height());
    if (check == "print") {
        source.setDotsPerMeterX(11811); // 300 DPI, five inches wide
        source.setDotsPerMeterY(11811);
        QBuffer jpeg;
        QVERIFY(jpeg.open(QIODevice::WriteOnly));
        QVERIFY(source.save(&jpeg, "jpg"));
        auto untagged = jpeg.data();
        const auto jfif = untagged.indexOf("JFIF");
        QVERIFY(jfif >= 0);
        untagged[jfif + 7] = 0; // Aspect ratio only.
        QVERIFY(writeBytes(folder.filePath("untagged.jpg"), untagged));
    }
    QVERIFY(source.save(name));
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager && manager->loadVolume(name, false));
    QTRY_VERIFY(view->pages().size() == 1 && view->pages().front().image().path == check + ".png");
    auto &page = view->pages().front();
    auto *status = window->statusBar()->findChild<QLabel *>("statusLabel");
    QVERIFY(status);
    QVERIFY(qApp->profile().view.fitting);

    if (check == "presets") {
        const auto policy = qApp->profile().view.zoomOnChange;
        const auto restoreFit = qScopeGuard([&] { action("actionFitToWindow")->trigger(); });
        QTest::keyClick(view, Qt::Key_9);
        QCOMPARE(qApp->profile().view.fitMode, qvEnums::FitToWidth);
        for (int factor : {4, 2, 3, 1, 1}) {
            QTest::keyClick(view, Qt::Key(Qt::Key_0 + factor));
            QTRY_COMPARE(page.bounds().size().toSize(), original * factor);
            QCOMPARE(page.scale(), qreal(factor));
            QVERIFY(!qApp->profile().view.fitting && !action("actionFitting")->isChecked());
            QCOMPARE(qApp->profile().view.fitMode, qvEnums::FitToWidth);
            QCOMPARE(qApp->profile().view.zoomOnChange, policy);
        }
        action("actionZoomIn")->trigger();
        QCOMPARE(page.scale(), 1.5);
        QTest::keyClick(view, Qt::Key_8);
        QVERIFY(qApp->profile().view.fitting);
        QCOMPARE(qApp->profile().view.fitMode, qvEnums::FitToRealSize);
        QTest::keyClick(view, Qt::Key_0);
        QCOMPARE(qApp->profile().view.fitMode, qvEnums::FitToRect);
        QVERIFY(action("actionFitting")->isChecked());
        return;
    }

    if (check == "viewport") {
        qApp->profile().shader.effect = qvEnums::CpuEwaLanczosSharp;
        const auto restorePreview = qScopeGuard([&] { qApp->profile().shader.backgroundScaling = true; });
        for (bool preview : {true, false}) {
            qApp->profile().shader.backgroundScaling = preview;
            const auto zoom = preview ? 3 : 4;
            const int steps = preview ? 3 : 1;
            for (int i = 0; i < steps; ++i)
                action("actionZoomIn")->trigger();
            const auto &fit = page.image().fitted;
            QTRY_VERIFY_WITH_TIMEOUT(page.scale() == zoom && !fit.pixels().isNull(), 10000);
            QVERIFY(!fit.key().window.isEmpty());
            const auto full = FittedRaster::scale(source, FittedRaster::keyFor(source, original * zoom,
                                                                               {qvEnums::CpuEwaLanczosSharp}));
            QCOMPARE(full.size(), original * zoom);
            for (int fraction : {0, 2, 5, 12, 50, 95, 100, 91, 4, 0, 5, 85, 79, 45, 50, 9, 4, 100}) {
                for (auto *bar : {view->horizontalScrollBar(), view->verticalScrollBar()})
                    bar->setValue(bar->maximum() * fraction / 100);
                const auto pos = view->mapToScene(QPoint()).toPoint();
                const auto drawn = view->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
                QVERIFY2(drawn == full.copy(QRect(pos, drawn.size())),
                         qPrintable(QString("zoom %1 at %2%").arg(zoom).arg(fraction)));
            }
        }
        return;
    }

    if (check == "background") {
        auto *background = window->findChild<QAction *>("actionBackgroundScaling");
        QVERIFY(background && background->isChecked());
        const auto reset = qScopeGuard([&] {
            if (!background->isChecked())
                background->trigger();
            action("actionShaderBilinear")->trigger();
        });
        action("actionShaderCpuEwaLanczosSharp")->trigger();
        QCOMPARE(page.scale(), 1.0);
        const auto bounds = page.bounds();
        const auto scene = view->sceneRect();
        background->trigger();
        // No event processing between steps. Keep the current image and
        // geometry until the newest request has finished, even on reversal.
        action("actionZoomIn")->trigger();
        QVERIFY(page.image().fitted.pending());
        QCOMPARE(page.scale(), 1.0);
        QCOMPARE(page.bounds(), bounds);
        QCOMPARE(view->sceneRect(), scene);
        action("actionZoomIn")->trigger();
        QCOMPARE(page.scale(), 1.0);
        QTRY_COMPARE_WITH_TIMEOUT(page.scale(), 2.0, 10000);
        QCOMPARE(page.image().fitted.pixels().size(), original * 2);
        QCOMPARE(page.bounds().size().toSize(), original * 2);
        background->trigger();
        action("actionZoomOut")->trigger();
        QCOMPARE(page.scale(), 1.5);
        QVERIFY(page.image().fitted.pending());
        QTRY_COMPARE_WITH_TIMEOUT(page.image().fitted.pixels().size(), original * 1.5, 10000);
        return;
    }

    if (check == "elide") {
        for (int w : {640, 1720, 750}) {
            window->resize(w, 600);
            QTRY_COMPARE(window->width(), w);
            const auto expected = [&] {
                return status->fontMetrics().elidedText(longText, Qt::ElideMiddle,
                                                       status->contentsRect().width());
            };
            QTRY_COMPARE(status->text(), expected());
        }
        return;
    }

    if (check == "height" || check == "print") {
        const auto id = check == "height" ? "actionFitToHeight" : "actionFitToRealSize";
        auto &keys = window->shortcuts().keys;
        auto *fit = keys.actions().value(id);
        QVERIFY2(fit, id);
        const auto previous = keys.keyMaps().value(id);
        const auto restoreMode = qScopeGuard([&] {
            keys.updateKey(id, previous);
            window->resetShortcutKeys();
            action("actionFitToWindow")->trigger();
        });
        keys.updateKey(id, QKeySequence("Ctrl+Shift+F6"));
        window->resetShortcutKeys();
        action("actionZoomIn")->trigger();
        QTest::keyClick(view, Qt::Key_F6, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(fit->isChecked() && action("actionFitting")->isChecked());
        QVERIFY(!action("actionFitToWindow")->isChecked());
        for (const int width : {840, 720}) {
            window->resize(width, 620);
            if (check == "height") {
                QTRY_COMPARE(qRound(page.bounds().height()), view->viewport()->height());
                QVERIFY(page.bounds().width() > view->viewport()->width());
                auto *bar = view->horizontalScrollBar();
                QTRY_VERIFY(bar->maximum() > 0);
                QTRY_VERIFY(qAbs(bar->value() - bar->maximum() / 2) <= 1);
                QCOMPARE(view->verticalScrollBar()->maximum(), 0);
                bar->setValue(bar->maximum());
                view->readyForPaint();
                QCOMPARE(bar->value(), bar->maximum());
            } else {
                const auto *screen = view->screen();
                const QSize expected(qRound(5 * screen->physicalDotsPerInchX() * screen->devicePixelRatio()),
                                     qRound(3 * screen->physicalDotsPerInchY() * screen->devicePixelRatio()));
                QTRY_COMPARE(page.bounds().size().toSize(), expected);
            }
        }
        action("actionZoomIn")->trigger();
        QVERIFY(!qApp->profile().view.fitting);
        fit->trigger();
        QVERIFY(fit->isChecked() && qApp->profile().view.fitting);
        if (check == "print") {
            const auto inches = page.bounds().size().toSize();
            action("actionNextPage")->trigger();
            QTRY_VERIFY(!view->pages().empty() && view->pages().front().image().path == "untagged.jpg");
            QTRY_COMPARE(view->pages().front().bounds().size().toSize(), original);
            QTRY_VERIFY(status->text().contains("1:1"));
            QCOMPARE(view->pages().front().scale(), 1.0);
            QVERIFY(fit->isChecked() && qApp->profile().view.fitting);
            action("actionPrevPage")->trigger();
            QTRY_VERIFY(!view->pages().empty() && view->pages().front().image().path == "print.png");
            QTRY_COMPARE(view->pages().front().bounds().size().toSize(), inches);
            QTRY_VERIFY(!status->text().contains("1:1"));
        }
        return;
    }

    if (check == "percent") {
        QTRY_COMPARE(status->text(), QString("100%"));
        action("actionZoomIn")->trigger();
        QTRY_COMPARE(status->text(), QString("150%"));
        action("actionZoomIn")->trigger();
        QTRY_COMPARE(status->text(), QString("200%"));
        action("actionFitting")->trigger();
        QTRY_COMPARE(status->text(), QString("100%"));
        return;
    }

    action("actionZoomIn")->trigger();
    QVERIFY(!qApp->profile().view.fitting);
    if (check == "fit") {
        for (auto *id : {"actionFitToWindow", "actionFitToWidth", "actionFitToWindow"}) {
            action(id)->trigger();
            QVERIFY(qApp->profile().view.fitting);
            QVERIFY(action(id)->isChecked());
            QVERIFY(action("actionFitting")->isChecked());
            const auto fit = original.scaled(view->viewport()->size(), Qt::KeepAspectRatio);
            const int width = qApp->profile().view.fitMode == qvEnums::FitToRect ? fit.width() : view->viewport()->width();
            QCOMPARE(qRound(page.bounds().width()), width);
            action("actionZoomIn")->trigger();
        }
        return;
    }

    if (check == "wheel") {
        const auto before = page.scale();
        const auto p = view->viewport()->rect().center();
        const auto global = view->viewport()->mapToGlobal(p);
        auto &mouse = window->shortcuts().mouse;
        auto saved(mouse);
        QAction context;
        QSignalSpy clicked(&context, &QAction::triggered);
        const auto restoreMouse = qScopeGuard([&] { mouse = saved; });
        mouse.actions()["actionContextMenu"] = &context;
        mouse.updateKey("actionContextMenu", QMouseSequence("+::RightButton, Ctrl+::RightButton"));
        auto press = [&](Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
            QMouseEvent down(QEvent::MouseButtonPress, p, global, Qt::RightButton,
                             Qt::RightButton, modifiers);
            QApplication::sendEvent(view->viewport(), &down);
        };
        auto release = [&] {
            QContextMenuEvent menu(QContextMenuEvent::Mouse, p, global);
            QApplication::sendEvent(view->viewport(), &menu);
        };
        press();
        release();
        release();
        QCOMPARE(clicked.size(), 1);
        press(Qt::ControlModifier);
        QCOMPARE(clicked.size(), 2);
        release();
        QCOMPARE(clicked.size(), 2);
        for (bool right : {false, true}) {
            if (right)
                press();
            for (int direction : {120, -120}) {
                QWheelEvent event(p, view->viewport()->mapToGlobal(p), {}, QPoint(0, direction),
                                  right ? Qt::RightButton : Qt::NoButton,
                                  right ? Qt::NoModifier : Qt::ControlModifier, Qt::NoScrollPhase, false);
                QApplication::sendEvent(view->viewport(), &event);
                QVERIFY(event.isAccepted());
                if (direction > 0)
                    QVERIFY(page.scale() > before);
            }
            QCOMPARE(page.scale(), before);
        }
        release();
        QCOMPARE(clicked.size(), 2); // A right-button wheel gesture consumes the click.
        return;
    }

    const auto middle = [&] {
        const auto rect = page.bounds();
        const auto p = view->mapToScene(view->viewport()->rect().center()) - rect.topLeft();
        return QPointF(p.x() / rect.width(), p.y() / rect.height());
    };
    QTRY_VERIFY2_WITH_TIMEOUT(QLineF(middle(), QPointF(0.5, 0.5)).length() < 0.003,
                              qPrintable(QString("center %1, %2").arg(middle().x()).arg(middle().y())), 1000);
    action("actionZoomIn")->trigger();
    view->horizontalScrollBar()->setValue(170);
    view->verticalScrollBar()->setValue(105);
    const auto point = middle();
    for (auto *id : {"actionZoomIn", "actionZoomIn", "actionZoomOut", "actionZoomOut"}) {
        action(id)->trigger();
        QTRY_VERIFY2_WITH_TIMEOUT(QLineF(middle(), point).length() < 0.003,
                                  qPrintable(QString("center drift %1, %2")
                                             .arg(middle().x() - point.x()).arg(middle().y() - point.y())), 1000);
    }
}

void ViewerTest::spreadPageLifetime()
{
    PageManager pages(nullptr, qApp->profile(), *qApp->bookshelfManager());
    ImageView display;
    display.setPageManager(&pages);
    QImage source(12, 16, QImage::Format_RGB32);
    source.fill(Qt::cyan);
    display.addImage(ImageContent(source, "second", source.size(), 0), true);
    QPointer<const PageContent> saved = &display.pages()[0];
    QSignalSpy destroyed(saved, &QObject::destroyed);
    display.addImage(ImageContent(source, "first", source.size(), 0), false);
    QCOMPARE(display.pages().size(), 2);
    QCOMPARE(destroyed.count(), 0);
    QCOMPARE(saved.data(), &display.pages()[1]);
    QCOMPARE(display.scene()->items().size(), 2);
    display.clearImages();
    QCOMPARE(destroyed.count(), 1);
    QVERIFY(!saved);
    QVERIFY(display.scene()->items().isEmpty());
}
