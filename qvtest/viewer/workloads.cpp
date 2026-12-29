#include "tst_viewer.h"
#include "fileloaderarchive.h"
#include "viewermetrics.h"
#include "volumemanagerbuilder.h"
#include <QImageReader>
#ifdef _DEBUG
#include <crtdbg.h>
#endif

using namespace ViewerFixtures;

void ViewerTest::navigation()
{
    if (functionalOnly) {
        auto *pages = window->findChild<PageManager *>();
        auto *status = window->findChild<QLabel *>("statusLabel");
        auto *slider = window->findChild<QSlider *>("pageSlider");
        QVERIFY(pages && status && slider);
        // Start without an index or page bar, like an empty window.
        QVERIFY(!pages->loadVolume(root() + "/missing"));
        QCoreApplication::processEvents();
        QVERIFY(!slider->isVisible());
        QImage preview;
        QString caption;
        bool interactive = false;
        QObject observer;
        connect(pages, &PageManager::volumeVisited, &observer, [&] {
            if (pages->size())
                return;
            preview = view->viewport()->grab().toImage();
            caption = status->text();
            interactive = slider->isEnabled();
        });
        window->loadVolume(page(0));
        QTRY_VERIFY(!pages->openingImage());
        QTRY_COMPARE(center(), pageColor(0));
        const auto settled = view->viewport()->grab().toImage();
        const bool ready = slider->isVisible() && slider->isEnabled();
        QVERIFY(window->grab().save("viewer.png"));
        window->loadVolume(page(8));
        QTRY_COMPARE(center(), pageColor(8));
        QVERIFY(ready);
        QVERIFY(!preview.isNull());
        QCOMPARE(preview, settled);
        QCOMPARE(caption, QFileInfo(page(0)).fileName());
        QVERIFY(!interactive);
        return;
    }
    int before = paints;
    QElapsedTimer clock;
#ifdef QV_PROFILE_VIEWER
    ViewerMetrics::PagePaint paint{clock};
    QJsonArray nextPaint, previousPaint;
    paint.expect(QFileInfo(page(0)).fileName());
#endif
    clock.start();
    window->loadVolume(page(0));
    const double open = waitForPage(0, before, clock);
    QVERIFY(open >= 0);
    measurements["openMs"] = open;
    // Keep the immediate capture here. Never wait for the page bar
    // before measuring the first forward request.
    QVERIFY(window->grab().save("opening.png"));

#ifdef QV_PROFILE_VIEWER
    QVERIFY(paint.ms >= 0 && paint.ms <= open);
    measurements["paintMs/open"] = paint.ms;
    recordStages("open");
#endif
    ViewerMetrics::requests = ViewerMetrics::ready = 0;
    interimFrames = 0;
    QJsonArray forward, reverse, resources;
    const int cycles = qMax(1, qEnvironmentVariableIntValue("QV_NAVIGATION_CYCLES"));
    for (int round = 0; round < cycles; ++round) {
        for (int i = 1; i <= 38; ++i) {
            const int pageNumber = i <= 19 ? i : 38 - i;
#ifdef QV_PROFILE_VIEWER
            paint.expect(QFileInfo(page(pageNumber)).fileName());
#endif
            before = paints;
            clock.restart();
            action(i <= 19 ? "actionNextPage" : "actionPrevPage")->trigger();
            const double ms = waitForPage(pageNumber, before, clock);
            QVERIFY2(ms >= 0, qPrintable(QString::number(pageNumber)));
            (i <= 19 ? forward : reverse).append(ms);
#ifdef QV_PROFILE_VIEWER
            QVERIFY(paint.ms >= 0 && paint.ms <= ms);
            (i <= 19 ? nextPaint : previousPaint).append(paint.ms);
#endif
        }
        resources.append(processSample());
    }
    measurements["forwardMs"] = forward;
    measurements["reverseMs"] = reverse;
    measurements["resources"] = resources;
    measurements["readyPages"] = ViewerMetrics::ready.load();
    measurements["pageRequests"] = ViewerMetrics::requests.load();
    measurements["interimFrames"] = interimFrames;

#ifdef QV_PROFILE_VIEWER
    measurements["paintMs/forward"] = nextPaint;
    measurements["paintMs/reverse"] = previousPaint;
    recordStages("turns");
#endif
    auto *slider = window->findChild<QSlider *>("pageSlider");
    QVERIFY(slider);
    // Each cycle returns to page zero. Capture the settled controls
    // outside the measured intervals for comparison with older versions.
    QTRY_COMPARE(slider->value(), 1);
    QVERIFY(window->grab().save("viewer.png"));
#ifdef QV_PROFILE_VIEWER
    profileSingleTurns(false);
    if (!QTest::currentTestFailed())
        profileSingleTurns(true);
    if (QTest::currentTestFailed())
        return;
#endif
    QJsonArray jumps;
    for (int index : {14, 6, 18, 3, 10, 0}) {
        before = paints;
        clock.restart();
        slider->setValue(index + 1);
        const double ms = waitForPage(index, before, clock);
        QVERIFY(ms >= 0);
        jumps.append(ms);
    }
    measurements["jumpMs"] = jumps;
#ifdef QV_PROFILE_VIEWER
    recordStages("jumps");
#endif

    before = paints;
    clock.restart();
    for (int i = 0; i < 8; ++i)
        action("actionNextPage")->trigger();
    const double burst = waitForPage(8, before, clock);
    QVERIFY(burst >= 0);
    measurements["burstMs"] = burst;
}

void ViewerTest::decode()
{
    QJsonArray rows;
    const auto measure = [&](const QString &source, const QByteArray &bytes, double readMs) {
        QBuffer buffer;
        buffer.setData(bytes);
        QVERIFY(buffer.open(QIODevice::ReadOnly));
        QElapsedTimer clock;
        clock.start();
        QImageReader reader(&buffer);
        reader.setAutoTransform(true);
        QImage image = reader.read();
        const double decode = clock.nsecsElapsed() / 1e6;
        QVERIFY2(!image.isNull(), qPrintable(source + ": " + reader.errorString()));
        clock.restart();
        if (image.colorSpace().isValid())
            image.convertToColorSpace(QColorSpace::SRgb);
        image.convertTo(QImage::Format_ARGB32);
        const double convert = clock.nsecsElapsed() / 1e6;
        clock.restart();
        const auto scaled = image.scaled(1024, 740, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        const double scale = clock.nsecsElapsed() / 1e6;
        QVERIFY(!scaled.isNull());
        const QByteArrayView pixels(reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes());
        const auto hash = QCryptographicHash::hash(pixels, QCryptographicHash::Sha256);
        rows.append(QJsonObject{{"source", source}, {"bytes", bytes.size()},
                                {"width", image.width()}, {"height", image.height()},
                                {"readMs", readMs}, {"decodeMs", decode},
                                {"convertMs", convert}, {"scaleMs", scale},
                                {"pixelSha256", QString::fromLatin1(hash.toHex())}});
    };
    const auto measureFiles = [&](const QString &prefix, const QString &path, QStringList names) {
        for (const auto &name : names) {
            QFile file(QDir(path).filePath(name));
            QElapsedTimer clock;
            clock.start();
            QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
            const auto bytes = file.readAll();
            measure(prefix + name, bytes, clock.nsecsElapsed() / 1e6);
        }
    };
    const QDir formats("fixtures/formats");
    measureFiles("generated/", formats.path(), formats.entryList(QDir::Files, QDir::Name));
    const auto heif = qEnvironmentVariable("QV_TEST_HEIF");
    if (!heif.isEmpty())
        measureFiles("sample/", heif, {"example.heic", "example.avif", "RGBA_12__128x128.heif"});
    const auto extra = qEnvironmentVariable("QV_WORKLOAD");
    if (!extra.isEmpty()) {
        const auto files = QDir(extra).entryList(QDir::Files, QDir::Name);
        QVERIFY(!files.isEmpty());
        measureFiles("extra/", extra, files);
    }
    QElapsedTimer clock;
    clock.start();
    FileLoaderArchive archive(nullptr, qEnvironmentVariable("QV_TEST_ZIP"));
    QCOMPARE(archive.contents().size(), 1);
    const auto member = archive.getFile(archive.contents().first());
    measure("archive/test.bmp", member, clock.nsecsElapsed() / 1e6);
    measurements["decode"] = rows;
}

void ViewerTest::linkedFolders()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const auto effect = qApp->profile().shader.effect;
    const auto restore = qScopeGuard([&] { qApp->profile().shader.effect = effect; });
    const QDir source(root() + "/links/source-pages");
    const QDir linked(root() + "/links/linked-pages");
    const QFileInfo link(linked.path());
    QVERIFY(link.isSymLink() || link.isJunction());
    QCOMPARE(QDir::fromNativeSeparators(link.isJunction() ? link.junctionTarget() : link.symLinkTarget()), source.absolutePath());
    measurements["linkedFolderKind"] = link.isJunction() ? "junction" : "symlink";
    QJsonArray trials;
    int n = 0;
    for (auto filter : {qvEnums::CpuBicubic, qvEnums::CpuLanczos3, qvEnums::CpuLanczos4}) {
        qApp->profile().shader.effect = filter;
        for (const auto &folder : {source, linked}) {
            const auto name = QString::number(++n) + "/photo.png";
            QVERIFY(source.mkpath(QString::number(n)));
            QVERIFY(QFile::copy(page(n), source.filePath(name)));
            const int before = paints;
            QElapsedTimer clock;
            clock.start();
            QVERIFY(pages->loadVolume(folder.filePath(name), false));
            const auto elapsed = waitForPage(n, before, clock);
            QVERIFY(elapsed >= 0);
            trials.append(elapsed);
        }
    }
    measurements["linkedFolderOpenMs"] = trials;

    auto *manager = window->findChild<ThumbnailManager *>();
    QVERIFY(manager);
    const auto initial = manager->volumes().size();
    CatalogRecord request{};
    request.name = "Linked pages";
    request.path = root() + "/links";
    auto *job = indexCatalog(manager, request);
    QVERIFY(job);
    QVERIFY(job->result().created);
    // The root, one copy of the source and six books.
    QCOMPARE(manager->volumes().size(), initial + 8);
}

void ViewerTest::memoryDiagnostics()
{
    QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
    const auto dir = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir();
    QJsonArray samples;
    for (int i = 0; i < 32; ++i) {
        {
            const auto path = dir.filePath(i % 2 ? "pages.7z" : "pages.cbz");
            VolumeManagerBuilder builder(path, volumeOptions());
            auto volume = builder.build(true);
            QVERIFY(volume);
            const int index = i % 12;
            QCOMPARE(volume->getIndexedImageContent(index).pixels.pixelColor(0, 0), pageColor(index + 1));
        }
        if (i % 8 == 7) {
            QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
#ifdef _DEBUG
            QVERIFY(_CrtCheckMemory());
#endif
            samples.append(processSample());
        }
    }
    measurements["archiveCycles"] = samples;
    const int before = samples.first().toObject()["handles"].toInt();
    const int after = samples.last().toObject()["handles"].toInt();
    QVERIFY(before > 0 && after <= before + 4);
}
