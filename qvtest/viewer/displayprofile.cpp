#include "tst_viewer.h"
#include <algorithm>
#include <array>
#include "viewermetrics.h"
#include "rendering/viewportraster.h"
#ifdef QV_WITH_D3D11
#include "gpu.h"
#endif

using namespace ViewerFixtures;

namespace {
QString filterName(qvEnums::ShaderEffect effect)
{
    return QString::fromLatin1(QMetaEnum::fromType<qvEnums::ShaderEffect>().valueToKey(effect));
}

QString pixelHash(const QImage &image)
{
    const auto pixels = image.convertToFormat(QImage::Format_ARGB32);
    const QByteArrayView data(reinterpret_cast<const char *>(pixels.constBits()), pixels.sizeInBytes());
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

void writeRenderResults(QJsonObject &measurements, const QJsonObject &hashes)
{
    measurements["resizing"] = hashes;
#ifdef QV_WITH_D3D11
    const auto gpu = QZimg::gpu::stats();
    measurements["gpu"] = QJsonObject{{"adapter", gpu.adapter}, {"uploads", qint64(gpu.uploads)},
                                      {"frames", qint64(gpu.frames)}, {"textureBytes", qint64(gpu.textureBytes)}};
#endif
}

struct Frame {
    QElapsedTimer clock;
    QString file;
    QColor color;
    bool launch;
    double first = -1;
    double final = -1;
    QSize firstViewport;
};

// Only the currently observed viewport paint on the GUI thread writes here.
Frame *observed = nullptr;

struct PairPaint {
    QElapsedTimer clock;
    QString path;
    double first = -1;
    double both = -1;
    double complete = -1;
};
PairPaint *pairPaint = nullptr;
}

void recordDisplayPaint(ImageView &view)
{
    if (pairPaint && view.pages().size() == 3 && view.pages()[0].image().path == pairPaint->path) {
        const auto &row = view.pages();
        const bool a = !row[0].image().pixels.isNull();
        const bool b = !row[1].image().pixels.isNull();
        const double ms = pairPaint->clock.nsecsElapsed() / 1e6;
        if (pairPaint->first < 0 && (a || b))
            pairPaint->first = ms;
        if (pairPaint->both < 0 && a && b)
            pairPaint->both = ms;
        if (pairPaint->complete < 0 && a && b && !row[2].image().pixels.isNull())
            pairPaint->complete = ms;
        return;
    }
    if (view.pages().size() != 1)
        return;
    const auto &image = view.pages().front().image();
    if (auto *paint = ViewerMetrics::PagePaint::active; paint && paint->file == image.path) {
        paint->ms = paint->clock.nsecsElapsed() / 1e6;
        ViewerMetrics::PagePaint::active = nullptr;
    }
    if (!observed || observed->final >= 0)
        return;
    if (image.pixels.isNull() || (!observed->file.isEmpty() && image.path != observed->file))
        return;
    const auto color = image.pixels.pixelColor(image.pixels.rect().center());
    const auto matches = [&](QColor sample) {
        return qAbs(sample.red() - observed->color.red()) <= 3
            && qAbs(sample.green() - observed->color.green()) <= 3
            && qAbs(sample.blue() - observed->color.blue()) <= 3;
    };
    if (!matches(color))
        return;
    const double now = observed->launch ? processSample()["elapsedMs"].toDouble()
                                        : observed->clock.nsecsElapsed() / 1e6;
    if (observed->first < 0) {
        observed->first = now;
        observed->firstViewport = view.viewport()->size();
    }
    const auto effect = qApp->profile().shader.effect;
    if (effect >= qvEnums::UsingFixedShader || image.fitted.key().target == image.pixels.size()
        || (!image.fitted.pixels().isNull() && image.fitted.key().effect == effect))
        observed->final = now;
}

void ViewerTest::profileComparison()
{
    if (functionalOnly)
        QSKIP("Comparison profiling requires a measured run");
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    auto &profile = qApp->profile();
    profile.view.fitting = true;
    profile.view.fitMode = qvEnums::FitToRect;
    profile.shader.effect = qvEnums::Bilinear;
    using Scale = qvEnums::DifferenceScale;
    const QDir folder(root() + "/cards");
    QVERIFY(folder.mkpath("a") && folder.mkpath("b") && folder.mkpath("mixed/a") && folder.mkpath("mixed/b"));
    QImage a(1800, 2520, QImage::Format_RGB32);
    for (int y = 0; y < a.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(a.scanLine(y));
        for (int x = 0; x < a.width(); ++x)
            line[x] = qRgb(x / 8 + y / 16, y / 10 + (x ^ y) % 21, (x * y) % 227);
    }
    QImage b = a.flipped(Qt::Horizontal);
    QJsonObject kernels;
    for (auto mode : {Scale::Direct, Scale::Half, Scale::Normalized, Scale::Logarithmic}) {
        QJsonArray times;
        for (int repeat = 0; repeat < 5; ++repeat) {
            QElapsedTimer timer;
            timer.start();
            auto image = FolderComparison::difference(a, b, mode);
            times.append(timer.nsecsElapsed() / 1e6);
            QVERIFY(!image.isNull());
        }
        kernels[QString::fromLatin1(QMetaEnum::fromType<Scale>().valueToKey(int(mode)))] = times;
    }
    measurements["differenceMs"] = kernels;
    const auto left = folder.filePath("a");
    const auto right = folder.filePath("b");
    QVERIFY(a.save(left + "/0.jpg", "JPEG", 92));
    QVERIFY(b.save(right + "/0.jpg", "JPEG", 92));
    for (int i = 1; i < 12; ++i) {
        const auto suffix = QStringLiteral("/%1.jpg").arg(i);
        QVERIFY(QFile::copy(left + "/0.jpg", left + suffix));
        QVERIFY(QFile::copy(right + "/0.jpg", right + suffix));
    }
    const auto mixedLeft = folder.filePath("mixed/a"), mixedRight = folder.filePath("mixed/b");
    QVERIFY(a.save(mixedLeft + "/12.jpg", "JPEG", 92));
    QVERIFY(b.save(mixedRight + "/12.png"));
    profile.comparison = {left, right, true, Scale::Normalized};
    const auto listing = FolderComparison::scan(profile.comparison);
    const auto mixed = FolderComparison::scan({mixedLeft, mixedRight, true, Scale::Normalized});
    QVERIFY(listing && listing->size() == 12 && mixed && mixed->size() == 1);
    QJsonArray turns;
    for (int index : {0, 1, 2, 3, 4, 5, 6, 7, 8, 7, 6, 5, 4, 3, 2, 1, 0, -1}) {
        const auto &inputs = index < 0 ? *mixed : *listing;
        PairPaint frame{{}, QDir(inputs.options.left).filePath(inputs.left.images.at(qMax(0, index)))};
        pairPaint = &frame;
        const auto reset = qScopeGuard([] { pairPaint = nullptr; });
        frame.clock.start();
        if (turns.isEmpty())
            pages->compareFolders(*listing);
        else if (index < 0)
            pages->compareFolders(*mixed);
        else
            QVERIFY(pages->selectPage(index));
        while (frame.complete < 0 && frame.clock.elapsed() < 15000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            if (frame.complete < 0)
                QThread::usleep(250);
        }
        QVERIFY(frame.first >= 0 && frame.both >= frame.first && frame.complete >= frame.both);
        turns.append(QJsonObject{{"index", index}, {"first", frame.first}, {"both", frame.both},
                                 {"complete", frame.complete}});
        if (turns.size() == 1)
            QTest::qWait(750);
    }
    measurements["comparisonMs"] = turns;
}

void ViewerTest::profileDisplay()
{
    if (functionalOnly)
        QSKIP("Display profiling requires a measured run");
    const auto effect = filterName(qApp->profile().shader.effect);
    const QDir folder(qEnvironmentVariable("QV_DISPLAY_DIR"));
    QVERIFY(folder.exists("0700.jpg"));
    auto *slider = window->findChild<QSlider *>("pageSlider");
    QVERIFY(slider);
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    QJsonObject hashes;
    const auto measure = [&](QString name, QString file, QColor color, auto request) {
        Frame frame{{}, file, color, name == "startup"};
        observed = &frame;
        const auto clear = qScopeGuard([] { observed = nullptr; });
        double indexed = -1;
        QObject observer;
        connect(pages, &PageManager::pageChanged, &observer, [&] {
            if (indexed < 0 && !pages->openingImage() && pages->size())
                indexed = frame.launch ? processSample()["elapsedMs"].toDouble()
                                       : frame.clock.nsecsElapsed() / 1e6;
        });
        frame.clock.start();
        request();
        while (frame.final < 0 && frame.clock.elapsed() < 15000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            if (frame.final < 0)
                QThread::usleep(250);
        }
        QVERIFY2(frame.first >= 0 && frame.final >= frame.first, qPrintable(name + "/" + effect));
        while (indexed < 0 && frame.clock.elapsed() < 15000)
            QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 5);
        QVERIFY(!pages->openingImage());
        QVERIFY(indexed >= 0);
        if (frame.launch || name == "folder")
            QVERIFY(frame.first <= indexed);
        QCOMPARE(view->viewport()->size(), frame.firstViewport);
        const auto sample = center();
        QVERIFY(qAbs(color.red() - sample.red()) <= 3 && qAbs(color.green() - sample.green()) <= 3
                && qAbs(color.blue() - sample.blue()) <= 3);
        const auto key = name + "/" + effect;
        hashes[key] = pixelHash(view->viewport()->grab().toImage());
        measurements["firstMs/" + key] = frame.first;
        measurements["finalMs/" + key] = frame.final;
        measurements["readyMs/" + key] = indexed;
        recordStages(name);
    };
    measure("startup", "start.png", Qt::magenta, [&] { view->viewport()->update(); });
    measure("folder", "0512.png", Qt::magenta, [&] { window->loadVolume(folder.filePath("0512.png")); });
    QCOMPARE(slider->maximum(), 1024);
    ViewerMetrics::requests = ViewerMetrics::ready = 0;
    measure("jump", "0700.jpg", pageColor(2), [&] { slider->setValue(701); });
    QCOMPARE(ViewerMetrics::ready.load(), 0);
    QVERIFY(ViewerMetrics::requests.load() > 0);
    const auto books = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir();
    measure("archive", {}, pageColor(1), [&] { window->loadVolume(books.filePath("pages.cbz")); });
    writeRenderResults(measurements, hashes);
}

void ViewerTest::profileViewport()
{
    if (functionalOnly)
        QSKIP("Viewport profiling requires a measured run");
    QImage source(1280, 960, QImage::Format_RGB32);
    for (int y = 0; y < source.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(source.scanLine(y));
        for (int x = 0; x < source.width(); ++x)
            row[x] = qRgb(x * 13, y * 7, (x ^ y) * 31);
    }
    QJsonObject hashes;
    for (int zoom : {2, 4, 6}) {
        const auto target = source.size() * zoom;
        const QSize viewport(640 * zoom, 360 * zoom);
        const QRect view(QPoint((target.width() - viewport.width()) / 2,
                                (target.height() - viewport.height()) / 2), viewport);
        for (auto effect : {qvEnums::CpuEwaLanczosSharp, qvEnums::CpuLanczos3, qvEnums::CpuBicubic, qvEnums::CpuArea}) {
            const auto key = filterName(effect) + "/" + QString::number(zoom) + "x";
            const auto full = FittedRaster::keyFor(source, target, {effect});
            const auto region = ViewportRaster::initial(target, viewport, QRectF(view).center());
            const auto part = FittedRaster::keyFor(source, target, {effect}, region);
            QVERIFY(!part.window.isEmpty());
            QJsonArray whole, cropped, pan;
            // Warm both paths once, then reverse the order of every pair.
            for (int i = 0; i <= 6; ++i) {
                QImage all, patch;
                QElapsedTimer clock;
                for (int j = 0; j < 2; ++j) {
                    const bool window = (i + j) % 2;
                    clock.start();
                    auto result = FittedRaster::scale(source, window ? part : full);
                    const double ms = clock.nsecsElapsed() / 1e6;
                    if (i)
                        (window ? cropped : whole).append(ms);
                    (window ? patch : all) = std::move(result);
                }
                QCOMPARE(all.size(), target);
                QCOMPARE(patch.size(), region.size());
                if (i == 1)
                    hashes[key] = pixelHash(patch);
                ViewportRaster raster(source, part, patch);
                const auto moved = view.translated(viewport.width() / 6, 0);
                clock.start();
                const bool ready = raster.cover(moved);
                const double elapsed = clock.nsecsElapsed() / 1e6;
                QVERIFY(ready);
                if (i)
                    pan.append(elapsed);
                if (i == 1) {
                    // A very large full frame can exceed the texture budget
                    // while its window fits. Compare across backends as well.
                    const auto error = [&](const QImage &image, QRect area) {
                        int worst = 0;
                        for (int y = 0; y < area.height(); ++y) {
                            const auto *a = image.constScanLine(y);
                            const auto *b = all.constScanLine(y + area.y()) + 4 * area.x();
                            for (int x = 0; x < area.width() * 4; ++x)
                                worst = std::max(worst, std::abs(int(a[x]) - int(b[x])));
                        }
                        return worst;
                    };
                    const int worst = std::max(error(patch, region), error(raster.pixels(), raster.window()));
                    measurements["maxChannelError/" + key] = worst;
                    QVERIFY2(worst <= (full.sigmoid ? 1 : 0), qPrintable(key + " error " + QString::number(worst)));
                }
            }
            measurements["scale/" + key + "/full"] = whole;
            measurements["scale/" + key + "/window"] = cropped;
            measurements["scale/" + key + "/pan"] = pan;
        }
    }
    writeRenderResults(measurements, hashes);
}

void ViewerTest::profileScaling()
{
    if (functionalOnly)
        QSKIP("Scaling profiling requires a measured run");
    QElapsedTimer clock;
    clock.start();
    QVERIFY(waitForPage(-1, -1, clock) >= 0);
    QImage pattern(4096, 3072, QImage::Format_ARGB32);
    for (int y = 0; y < pattern.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(pattern.scanLine(y));
        for (int x = 0; x < pattern.width(); ++x)
            row[x] = qRgba(x, y, (x ^ y) * 31, x + 17 * y);
    }
    QJsonObject hashes, sizes;
    // Each filter leads once per full rotation of warm trials. Alternate the first
    // pixel format so that extended runs don't always penalize alpha.
    const auto trial = qEnvironmentVariableIntValue("QV_SCALE_TRIAL");
    std::array sources{pattern.convertToFormat(QImage::Format_RGB32), pattern};
    if (trial % 2)
        std::swap(sources.front(), sources.back());
    std::array effects{qvEnums::CpuBicubic, qvEnums::CpuSpline16, qvEnums::CpuSpline36,
                       qvEnums::CpuLanczos3, qvEnums::CpuMks2021, qvEnums::CpuEwaLanczosSharp,
                       qvEnums::CpuEwaRobidouxSharp, qvEnums::CpuArea, qvEnums::CpuEwaMitchell};
    std::rotate(effects.begin(), effects.begin() + (trial > 1 ? (trial - 2) % effects.size() : 0), effects.end());
    const auto measure = [&](const QImage &source, const QString &direction) {
        for (const auto effect : effects) {
            const auto key = filterName(effect) + direction + (source.hasAlphaChannel() ? "/alpha" : "/opaque");
            QImage first;
            QJsonArray samples;
            for (int i = 0; i < 6; ++i) {
                clock.restart();
                const auto scaled = FittedRaster::scale(source, {source.cacheKey(), {1440, 1080}, effect});
                const auto elapsed = clock.nsecsElapsed() / 1e6;
                QCOMPARE(scaled.size(), QSize(1440, 1080));
                if (i) {
                    samples.append(elapsed);
                    QCOMPARE(scaled, first);
                } else {
                    measurements["scale/" + key] = elapsed;
                    first = scaled;
                    hashes[key] = pixelHash(first);
                }
            }
            measurements["repeatScaleMs/" + key] = samples;
            // Each copy has a new image key, like a page change. Exclude
            // fixture copying and hashing, but include transfers and readback.
            QJsonArray changed;
            for (int i = 0; i < 3; ++i) {
                const QImage next = source.copy();
                QVERIFY(next.cacheKey() != source.cacheKey());
                clock.restart();
                const auto scaled = FittedRaster::scale(next, {next.cacheKey(), {1440, 1080}, effect});
                changed.append(clock.nsecsElapsed() / 1e6);
                QCOMPARE(scaled, first);
            }
            measurements["newImageMs/" + key] = changed;
            QJsonArray changing;
            for (const int width : {1280, 1344, 1408, 1472, 1536, 1600}) {
                const QSize target(width, width * 3 / 4);
                clock.restart();
                const auto scaled = FittedRaster::scale(source, {source.cacheKey(), target, effect});
                changing.append(clock.nsecsElapsed() / 1e6);
                QCOMPARE(scaled.size(), target);
                sizes[key + "/" + QString::number(width)] = pixelHash(scaled);
            }
            measurements["changingSizeMs/" + key] = changing;
            recordStages(key);
        }
    };
    for (const auto &source : sources) {
        measure(source, {});
        // Same destination as the reduction trial. Exercise exact 2x
        // enlargement and six fractional zoom ratios on actual input data.
        measure(source.copy(0, 0, 720, 540), "/up");
    }
    measurements["changingSize"] = sizes;
    writeRenderResults(measurements, hashes);
}
