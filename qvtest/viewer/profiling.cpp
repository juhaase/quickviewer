#include "tst_viewer.h"
#include "viewertrace.h"
#include "viewermetrics.h"
#include "pixelrows.h"
#include "volumemanagerbuilder.h"
#include <algorithm>
#include <map>
#include <mutex>

using namespace ViewerFixtures;

namespace ViewerTrace {
struct Counter {
    std::mutex lock;
    int active = 0;
    struct {
        int calls = 0, peak = 0;
        qint64 nanoseconds = 0, longest = 0;
    } sample;
};

static std::mutex registry;
static std::map<QString, Counter> counters;

Counter &counter(const char *name)
{
    // One registration per call site. References survive new registrations.
    const std::lock_guard lock(registry);
    return counters[QString::fromLatin1(name)];
}

Scope::Scope(Counter &counter) : m_counter(counter)
{
    const std::lock_guard lock(counter.lock);
    counter.sample.peak = std::max(counter.sample.peak, ++counter.active);
    m_clock.start();
}

Scope::~Scope()
{
    const auto ns = m_clock.nsecsElapsed();
    const std::lock_guard lock(m_counter.lock);
    --m_counter.active;
    ++m_counter.sample.calls;
    m_counter.sample.nanoseconds += ns;
    m_counter.sample.longest = std::max(m_counter.sample.longest, ns);
}

QJsonObject take()
{
    // Account for an in-flight operation in the interval where it finishes.
    QJsonObject rows;
    const std::lock_guard lock(registry);
    for (auto &[name, value] : counters) {
        const std::lock_guard sampleLock(value.lock);
        const auto data = std::exchange(value.sample, decltype(value.sample){});
        value.sample.peak = value.active;
        if (data.calls)
            rows[name] = QJsonObject{{"calls", data.calls}, {"totalNs", data.nanoseconds},
                                     {"maxNs", data.longest}, {"peak", data.peak}};
    }
    return rows;
}
}

void recordDisplayPaint(ImageView &view);

// Group synchronous and nested Qt events without changing their order.
bool QVApplication::notify(QObject *receiver, QEvent *event)
{
    switch (event->type()) {
    case QEvent::UpdateRequest: {
        QV_TRACE(Flush);
        return QApplication::notify(receiver, event);
    }
    case QEvent::Paint:
        if (auto *view = qobject_cast<ImageView *>(receiver->parent())) {
            QV_TRACE(ViewportPaint);
            const auto result = QApplication::notify(receiver, event);
            if (view->viewport() == receiver)
                recordDisplayPaint(*view);
            return result;
        }
        if (qobject_cast<QLabel *>(receiver)) {
            QV_TRACE(LabelPaint);
            return QApplication::notify(receiver, event);
        }
        break;
    case QEvent::LayoutRequest: {
        QV_TRACE(LayoutRequest);
        return QApplication::notify(receiver, event);
    }
    case QEvent::MetaCall: {
        QV_TRACE(QueuedCall);
        return QApplication::notify(receiver, event);
    }
    default:
        break;
    }
    return QApplication::notify(receiver, event);
}

void ViewerTest::recordStages(const QString &name)
{
    stages[name] = ViewerTrace::take();
}

void ViewerTest::cleanup()
{
    if (!functionalOnly)
        recordStages(QString::fromLatin1(QTest::currentTestFunction()));
}

void ViewerTest::profileSources()
{
    if (functionalOnly)
        QSKIP("Profiling requires a measured run");
    profileScrollingFolder();
    if (QTest::currentTestFailed())
        return;

    // Open real books with the normal prefetcher. Include archive enumeration,
    // serialized reads and frame validation.
    const auto books = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir();
    for (const auto &name : {QStringLiteral("pages.cbz"), QStringLiteral("pages.7z")}) {
        int before = paints;
        QElapsedTimer clock;
        clock.start();
        window->loadVolume(books.filePath(name));
        QVERIFY(waitForPage(1, before, clock) >= 0);
        QJsonArray turns;
        for (int i = 2; i <= 12; ++i) {
            before = paints;
            clock.restart();
            action("actionNextPage")->trigger();
            const auto time = waitForPage(i, before, clock);
            QVERIFY(time >= 0);
            turns.append(time);
        }
        measurements["turns/" + name] = turns;
        recordStages(name);
        profileArchiveReads(books.filePath(name));
    }

    profileInactiveVolume();
    recordStages("inactive");

    // Exercise both packed formats and the viewer's high quality CPU path.
    measurements["pixelRows"] = &QZimg::pixelRows() == &QZimg::portableRows ? "portable" : "avx2";
    const QImage alpha("fixtures/formats/large.png");
    QVERIFY(!alpha.isNull());
    QJsonObject hashes;
    for (const auto &source : {alpha, alpha.convertToFormat(QImage::Format_RGB32)}) {
        const auto name = source.hasAlphaChannel() ? QStringLiteral("alpha") : QStringLiteral("opaque");
        QJsonArray samples;
        for (int trial = 0; trial < 5; ++trial) {
            QElapsedTimer clock;
            clock.start();
            const auto result = FittedRaster::scale(source, {source.cacheKey(), {1440, 1080}, qvEnums::CpuBicubic});
            samples.append(clock.nsecsElapsed() / 1e6);
            QCOMPARE(result.size(), QSize(1440, 1080));
            const auto color = result.pixelColor(720, 540);
            QVERIFY(qAbs(color.red() - 31) <= 2 && qAbs(color.green() - 98) <= 2 && qAbs(color.blue() - 220) <= 2);
            QCOMPARE(color.alpha(), source.hasAlphaChannel() ? 127 : 255);
            const QByteArrayView data(reinterpret_cast<const char *>(result.constBits()), result.sizeInBytes());
            const auto hash = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
            if (trial)
                QCOMPARE(hash, hashes[name].toString());
            else
                hashes[name] = hash;
        }
        measurements["scale/" + name] = samples;
        recordStages(name);
    }

    measurements["resizing"] = hashes;

    // Compare overlapping decode work with the serial decode table. Keep
    // names and bytes local. Match concurrency to the viewer's page cache.
    const auto options = volumeOptions();
    const auto batch = [&](const QString &type, const QDir &dir, QStringList files) {
        QList<QFuture<ImageContent>> jobs;
        QElapsedTimer clock;
        clock.start();
        for (const auto &file : files.mid(0, options.imageLimit)) {
            jobs.append(QtConcurrent::run([decoder = options.decoder, path = dir.filePath(file), file] {
                return decoder.decode(file, FileLoaderDirectory::readFile(path));
            }));
        }
        for (auto &job : jobs)
            QVERIFY(!job.takeResult().pixels.isNull());
        measurements["batch/" + type] = clock.nsecsElapsed() / 1e6;
        recordStages(type);
    };
    const auto heif = qEnvironmentVariable("QV_TEST_HEIF");
    if (!heif.isEmpty())
        batch("heif", QDir(heif), {"example.heic", "example.avif", "RGBA_12__128x128.heif"});
    const auto extra = qEnvironmentVariable("QV_WORKLOAD");
    if (!extra.isEmpty()) {
        const QDir files(extra);
        for (const auto &type : {QStringLiteral("jxl"), QStringLiteral("png")}) {
            const auto names = files.entryList({"*." + type}, QDir::Files, QDir::Name);
            if (names.isEmpty() || (type == "jxl" && !qEnvironmentVariableIntValue("QV_TEST_JXL_ENABLED")))
                continue;
            batch(type, files, names);
            profileBook(files, type, names.front());
        }
    }
}

void ViewerTest::profileSingleTurns(bool idle)
{
    auto *pages = window->findChild<PageManager *>();
    auto *slider = window->findChild<QSlider *>("pageSlider");
    QVERIFY(pages && slider);
    // Every request starts with the previous page's controls up to date.
    // Time only the request, exactly like the continuous scrolling test.
    QSignalSpy details(pages, &PageManager::pageChanged);
    QElapsedTimer clock;
    ViewerMetrics::PagePaint paint{clock};
    for (bool forward : {true, false}) {
        QJsonArray first, elapsed;
        for (int step = 1; step <= 10; ++step) {
            const int index = forward ? step : 10 - step;
            // Separately measure requests after the controls have also
            // repainted, outside the interval timed by the original driver.
            if (idle)
                QTest::qWait(30);
            details.clear();
            paint.expect(QFileInfo(page(index)).fileName());
            const int before = paints;
            clock.start();
            action(forward ? "actionNextPage" : "actionPrevPage")->trigger();
            const auto time = waitForPage(index, before, clock);
            QVERIFY(paint.ms >= 0 && paint.ms <= time);
            first.append(paint.ms);
            elapsed.append(time);
            QVERIFY(!details.isEmpty() || details.wait());
            QCOMPARE(slider->value(), index + 1);
        }
        QString direction = forward ? "forward" : "reverse";
        if (idle)
            direction.prepend("idle-");
        measurements["singlePaintMs/" + direction] = first;
        measurements["singleMs/" + direction] = elapsed;
    }
    recordStages(idle ? "idleTurns" : "singleTurns");
}

void ViewerTest::profileScrollingFolder()
{
    const QDir folder(liveFolders.filePath("scrolling"));
    QVERIFY(makeScrollingFolder(folder));
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    window->loadVolume(folder.filePath("00.png"));
    QTRY_VERIFY(!pages->openingImage());
    QCOMPARE(pages->size(), 64);
    QTRY_COMPARE(center(), pageColor(0));
    // Prime the initial window once. No waits between turns, including
    // the reversal in the middle of a folder larger than the cache.
    QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
    recordStages("scrollingOpen");
    QElapsedTimer clock;
    ViewerMetrics::PagePaint paint{clock};
    for (bool forward : {true, false}) {
        const int ready = ViewerMetrics::ready.load();
        const int requests = ViewerMetrics::requests.load();
        const int interim = interimFrames;
        QJsonArray first, elapsed;
        constexpr int turns = 47;
        for (int i = 1; i <= turns; ++i) {
            const int index = forward ? i : turns - i;
            paint.expect(QFileInfo(page(index)).fileName());
            const int before = paints;
            clock.start();
            action(forward ? "actionNextPage" : "actionPrevPage")->trigger();
            const auto time = waitForPage(index % 20, before, clock);
            QVERIFY(paint.ms >= 0 && paint.ms <= time);
            first.append(paint.ms);
            elapsed.append(time);
        }
        QCOMPARE(ViewerMetrics::requests.load() - requests, turns);
        QCOMPARE(interimFrames, interim);
        const QString direction = forward ? "forward" : "reverse";
        measurements["scrollPaintMs/" + direction] = first;
        measurements["scrollMs/" + direction] = elapsed;
        measurements["scrollReady/" + direction] = ViewerMetrics::ready.load() - ready;
        recordStages("scroll-" + direction);
    }
}

void ViewerTest::profileArchiveReads(const QString &path)
{
    auto book = VolumeManagerBuilder(path, volumeOptions()).build(false);
    QVERIFY(book);
    const auto files = book->FileLoader()->contents();
    QCOMPARE(files.size(), 12);
    const auto read = [&](const QString &file) { return book->loadByteArrayByName(file); };
    QList<QByteArray> expected;
    for (const auto &file : files) {
        expected.append(read(file));
        QVERIFY(!expected.last().isEmpty());
    }
    QJsonArray totals;
    for (int i = 0; i < 10; ++i) {
        QElapsedTimer clock;
        clock.start();
        const auto batch = QtConcurrent::blockingMapped<QList<QByteArray>>(files, read);
        totals.append(clock.nsecsElapsed() / 1e6);
        QCOMPARE(batch, expected);
    }
    measurements["archiveMs/" + QFileInfo(path).fileName()] = totals;
}

void ViewerTest::profileInactiveVolume()
{
    // Eight 48 MiB rasters in one volume, as on a wide desktop with no
    // decoder-side shrinking. Sample only after all background work settles.
    const QDir folder(root() + "/fixtures/large-pages");
    QVERIFY(folder.mkpath("."));
    for (int i = 0; i < 8; ++i)
        QVERIFY(QFile::copy("fixtures/formats/large.png", folder.filePath(QString::number(i) + ".png")));
    auto options = volumeOptions();
    options.decoder.options.dontShrink = true;
    auto volume = VolumeManagerBuilder(folder.absolutePath(), options).build(false);
    QVERIFY(volume);
    QCOMPARE(volume->size(), 8);
    const auto sample = [] { return processSample()["workingSetBytes"].toDouble() / (1024 * 1024); };
    QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
    const auto before = sample();
    volume->prefetch(0, Prefetch::Normal, {});
    QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
    QList<qint64> keys;
    for (int i = 0; i < 8; ++i) {
        const auto page = volume->getIndexedImageContent(i);
        QCOMPARE(page.pixels.size(), QSize(4096, 3072));
        keys.append(page.pixels.cacheKey());
    }
    measurements["cacheMiB/active"] = sample() - before;
    QElapsedTimer clock;
    clock.start();
    volume->rememberPage(0);
    measurements["leaveMs/spread"] = clock.nsecsElapsed() / 1e6;
    QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
    measurements["cacheMiB/inactive"] = sample() - before;

    clock.restart();
    QCOMPARE(volume->bookmark(), std::optional<int>(0));
    volume->prefetch(0, Prefetch::Normal, {});
    for (int i = 0; i < 2; ++i) {
        const auto page = volume->getIndexedImageContent(i);
        QCOMPARE(page.pixels.cacheKey(), keys[i]);
        QCOMPARE(page.pixels.pixel(12, 12), qRgba(31, 98, 220, 127));
    }
    measurements["resumeMs/spread"] = clock.nsecsElapsed() / 1e6;
    QVERIFY(!volume->bookmark());
    QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
}

void ViewerTest::profileBook(const QDir &folder, const QString &type, const QString &start)
{
    // Time the actual file-association worker, then read the next pages
    // as fast as possible. Never copy or save the input pixels.
    const auto viewport = view->viewport()->size();
    auto options = volumeOptions();
    options.recursive = false;
    QElapsedTimer clock;
    clock.start();
    const auto source = options.decoder.readFile(folder.filePath(start), start);
    measurements["firstPage/" + type] = clock.nsecsElapsed() / 1e6;
    QVERIFY(!source.page.pixels.isNull());
    auto opening = QtConcurrent::run([builder = VolumeManagerBuilder(folder.absolutePath(), options), start, viewport, source] {
        return builder.buildForAssoc(start, viewport, source);
    });
    auto volume = opening.takeResult();
    QVERIFY(volume);
    const int first = volume->indexOf(start);
    QVERIFY(first >= 0);
    const int count = qMin(6, volume->size());
    for (int i = 0; i < count; ++i) {
        const int index = (first + i) % volume->size();
        if (i)
            volume->prefetch(index, Prefetch::Forward, viewport);
        const auto page = volume->getIndexedImageContent(index);
        const auto elapsed = clock.nsecsElapsed() / 1e6;
        QVERIFY(!page.pixels.isNull() || !page.animation.isNull());
        QVERIFY(page.path == volume->getIndexedFileName(index));
        if (i == 1)
            measurements["twoPages/" + type] = elapsed;
    }
    measurements["book/" + type] = clock.nsecsElapsed() / 1e6;
    recordStages("book-" + type);
}
