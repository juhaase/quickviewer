#include "tst_viewer.h"
#include "fileloader.h"
#include "volumemanagerbuilder.h"
#include "viewermetrics.h"
#include <QtConcurrent>
#include <algorithm>
#include <atomic>
#include <memory>

using namespace ViewerFixtures;

void ViewerTest::shuffleFolder()
{
    auto *pages = window->findChild<PageManager *>();
    auto *shuffle = action("actionShuffleFolder");
    QVERIFY(pages && !shuffle->isChecked());
    auto &profile = qApp->profile();
    const auto oldView = profile.view;
    const auto restore = qScopeGuard([&] {
        shuffle->setChecked(false);
        profile.view = oldView;
    });
    profile.view.dual = false;
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    for (int i = 1; i <= 8; ++i)
        QVERIFY(QFile::copy(page(i), folder.filePath(QString::number(i) + ".png")));
    QVERIFY(pages->loadVolume(folder.path()));
    QVERIFY(pages->selectPage(3));
    const auto first = pages->currentPageName();
    shuffle->trigger();
    QCOMPARE(pages->currentPageName(), first);
    QCOMPARE(pages->currentPage(), 0);
    QStringList order{first};
    while (pages->nextPage()) {
        QVERIFY(!order.contains(pages->currentPageName()));
        order << pages->currentPageName();
    }
    QCOMPARE(order.size(), 8);
    pages->onSlideShowStarted();
    pages->onSlideShowStopped();
    for (int i = 7; i >= 0; --i) {
        QCOMPARE(pages->currentPageName(), order[i]);
        if (i)
            QVERIFY(pages->prevPage());
    }
    QVERIFY(QFile::copy(page(1), folder.filePath("9.png")));
    QTRY_COMPARE(pages->size(), 9);
    pages->lastPage();
    QCOMPARE(pages->currentPageName(), QString("9.png"));
    QVERIFY(pages->selectPage(2));
    shuffle->trigger();
    QCOMPARE(pages->currentPageName(), order[2]);
    QCOMPARE(pages->currentPage(), order[2].left(1).toInt() - 1);
    const QDir second(liveFolders.filePath("shuffleOpen"));
    QVERIFY(second.mkpath("."));
    for (int i = 1; i <= 4; ++i)
        QVERIFY(QFile::copy(page(i), second.filePath(QString::number(i) + ".png")));
    shuffle->trigger();
    QVERIFY(pages->loadVolume(second.filePath("3.png")));
    QTRY_VERIFY(!pages->openingImage());
    QCOMPARE(pages->currentPage(), 0);
    QCOMPARE(pages->currentPageName(), QString("3.png"));
    action("actionSortByFileName")->trigger();
    QVERIFY(!shuffle->isChecked());
    QCOMPARE(pages->currentPage(), 2);
    QCOMPARE(pages->currentPageName(), QString("3.png"));
}

void ViewerTest::openLocation_data()
{
    QTest::addColumn<QString>("book");
    QTest::addColumn<QString>("suffix");
    QTest::addColumn<bool>("bookmark");
    QTest::addColumn<QString>("expected");
    QTest::newRow("bookmark") << QString("book") << QString("/second.png") << true << QString("second.png");
    QTest::newRow("member") << QString("book") << QString("::second.png") << false << QString("second.png");
    QTest::newRow("directory") << QString("book.png") << QString() << false << QString("first.png");
}

void ViewerTest::openLocation()
{
    QFETCH(QString, book);
    QFETCH(QString, suffix);
    QFETCH(bool, bookmark);
    QFETCH(QString, expected);
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const bool disabled = qApp->profile().files.disableHistory;
    const auto restore = qScopeGuard([&] { qApp->profile().files.disableHistory = disabled; });
    qApp->profile().files.disableHistory = true;

    QVERIFY(liveFolders.isValid());
    const auto folder = liveFolders.filePath(QString("location-%1/").arg(QTest::currentDataTag()) + book);
    QVERIFY(QDir().mkpath(folder));
    QVERIFY(QFile::copy(page(1), folder + "/first.png"));
    QVERIFY(QFile::copy(page(2), folder + "/second.png"));
    const auto path = folder + suffix;
    // A missing requested path must not resolve against the viewer's cwd.
    QCOMPARE(VolumeLocation::parse(folder + "/vanished.png").root, folder);
    if (bookmark) {
        QAction action;
        action.setData(path);
        window->onMenuLoadBookmark_triggered(&action);
    } else {
        window->loadVolume(path);
    }
    QTRY_COMPARE(pages->currentPagePath(), QDir::toNativeSeparators(folder + "/" + expected));
}

void ViewerTest::cachedSortOrder()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const auto restore = qScopeGuard([&] { action("actionSortByFileName")->trigger(); });
    QVERIFY(!pages->loadVolume(liveFolders.filePath("missing")));
    action("actionSortByModifiedTime")->trigger();
    QCOMPARE(qApp->profile().files.order, qvEnums::SortByModifiedTime);
    const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.cbz");
    const auto book = liveFolders.filePath("sorted.cbz");
    QVERIFY(QFile::copy(src, book));
    QVERIFY(pages->loadVolume(book));
    QTRY_COMPARE(center(), pageColor(12));
    QVERIFY(pages->loadVolume(QFileInfo(page(0)).absolutePath()));
    action("actionSortByFileNameDescending")->trigger();
    QTRY_COMPARE(center(), pageColor(19));
    action("actionSortByFileSize")->trigger();
    QVERIFY(pages->loadVolume(book));
    QCOMPARE(pages->currentPageName(), QString("chapter 1/page1.bmp"));
    action("actionNextPage")->trigger();
    QTRY_COMPARE(center(), pageColor(2));
    action("actionSortByFileSize")->trigger();
    QCOMPARE(pages->currentPage(), 1);
}

void ViewerTest::spreadNavigation()
{
    auto *pages = window->findChild<PageManager *>();
    auto *slider = window->findChild<QSlider *>("pageSlider");
    auto *label = window->findChild<QLabel *>("pageLabel");
    QVERIFY(pages && slider && label);
    const bool dual = qApp->profile().view.dual;
    const bool cover = qApp->profile().view.coverAlone;
    const bool disabled = qApp->profile().files.disableHistory;
    const auto restore = qScopeGuard([&] {
        qApp->profile().view.dual = dual;
        qApp->profile().view.coverAlone = cover;
        qApp->profile().files.disableHistory = disabled;
    });
    qApp->profile().files.disableHistory = true;
    qApp->profile().view.dual = true;
    qApp->profile().view.coverAlone = false;
    const QDir directory(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && directory.mkpath("."));
    for (int i = 0; i < 6; ++i)
        QVERIFY(QFile::copy(page(i), directory.filePath(QString::number(i) + ".png")));
    QVERIFY(pages->loadVolume(directory.path()));
    QCOMPARE(pages->currentPageCount(), 2);
    QTRY_COMPARE(slider->maximum(), 5);
    QVERIFY(!pages->prevPage());
    QVERIFY(pages->nextPage());
    QCOMPARE(pages->currentPage(), 2);
    pages->nextOnlyOnePage();
    QCOMPARE(pages->currentPage(), 3);
    QTRY_COMPARE(slider->maximum(), 6);
    pages->prevOnlyOnePage();
    QCOMPARE(pages->currentPage(), 2);
    QVERIFY(pages->prevPage());
    QCOMPARE(pages->currentPage(), 0);
    pages->fastForwardPage();
    QCOMPARE(pages->currentPage(), 5);
    pages->fastBackwardPage();
    QCOMPARE(pages->currentPage(), 0);
    qApp->profile().view.coverAlone = true;
    pages->firstPage();
    QCOMPARE(pages->currentPageCount(), 1);
    QVERIFY(pages->nextPage());
    QCOMPARE(pages->currentPage(), 1);

    // A two-page spread at the end used to leave the read cursor
    // on the last page even after returning to single-page mode.
    pages->selectPage(4);
    QCOMPARE(pages->currentPageCount(), 2);
    QTRY_COMPARE(label->text(), QString("(5-6/6)"));
    qApp->profile().view.dual = false;
    pages->reloadCurrentPage();
    QCOMPARE(label->text(), QString("(5/6)"));
    QCOMPARE(slider->maximum(), 6);
    QCOMPARE(pages->currentPageCount(), 1);
    QVERIFY(pages->nextPage());
    QCOMPARE(pages->currentPage(), 5);
    QVERIFY(!pages->nextPage());
}

void ViewerTest::volumeBoundaryActions()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const QDir root(liveFolders.filePath(QTest::currentTestFunction()));
    for (const auto &name : {"A", "B", "C", "D"})
        QVERIFY(root.mkpath(name));
    for (int i = 0; i < 3; ++i) {
        const QDir volume(root.filePath(QString(QChar('A' + i))));
        QVERIFY(QFile::copy(page(i * 2), volume.filePath("first.png")));
        QVERIFY(QFile::copy(page(i * 2 + 1), volume.filePath("second.png")));
    }
    QVERIFY(pages->loadVolume(root.filePath("A")));
    action("actionNextPageOrVolume")->trigger();
    QTRY_COMPARE(center(), pageColor(1));
    action("actionNextPageOrVolume")->trigger();
    QTRY_COMPARE(center(), pageColor(2));
    action("actionPrevPageOrVolume")->trigger();
    QTRY_COMPARE(center(), pageColor(1));
    action("actionNextVolume")->trigger();
    QTRY_COMPARE(center(), pageColor(2));
    action("actionPrevVolume")->trigger();
    QTRY_COMPARE(center(), pageColor(0));

    QVERIFY(root.mkpath("AA"));
    QVERIFY(QFile::copy(page(7), root.filePath("AA/inserted.png")));
    action("actionNextVolume")->trigger();
    QCOMPARE(pages->currentPageName(), QString("inserted.png"));
    QTRY_COMPARE(center(), pageColor(7));
}

void ViewerTest::progressAfterJump()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const auto key = QFileInfo(page(0)).absolutePath();
    QVERIFY(pages->loadVolume(key + "::01.png"));
    pages->selectPage(8);
    QTRY_COMPARE(center(), pageColor(8));
    auto *books = qApp->bookshelfManager();
    QTRY_COMPARE(books->at(key).CurrenPage, QString("08.png"));
    // Selection changes immediately. Record a bookmark only for a frame
    // that reached the viewport. The intermediate turns must coalesce.
    QSignalSpy controls(pages, &PageManager::pageChanged);
    pages->nextOnlyOnePage();
    QCOMPARE(pages->currentPage(), 9);
    view->viewport()->repaint();
    QCOMPARE(center(), pageColor(9));
    // The paint handler itself must return before touching the bookshelf.
    QCOMPARE(books->at(key).Current, 8);
    QCOMPARE(controls.count(), 0);
    QTRY_COMPARE(controls.count(), 1);
    QCOMPARE(books->at(key).Current, 9);
    pages->prevOnlyOnePage();
    QTRY_COMPARE(books->at(key).Current, 8);
    controls.clear();
    pages->firstPage();
    pages->nextOnlyOnePage();
    pages->lastPage();
    QCOMPARE(books->at(key).Current, 8);
    QTRY_COMPARE(controls.count(), 1);
    QVERIFY(books->at(key).Completed);
    QCOMPARE(books->at(key).Current, 0);
    pages->firstPage();
    QTRY_VERIFY(!books->at(key).Completed);
    auto *slider = window->findChild<QSlider *>("pageSlider");
    QVERIFY(slider);
    QTRY_COMPARE(slider->value(), 1);
    controls.clear();

    // Several correctly painted turns can fit in one display interval.
    // Start read-ahead and record each painted position immediately.
    // Publish only the latest controls when the event loop serves timers.
    for (int i = 1; i <= 3; ++i) {
        QVERIFY(pages->nextPage());
        view->viewport()->repaint();
        QCOMPARE(center(), pageColor(i));
        QCoreApplication::sendPostedEvents(pages, QEvent::MetaCall);
        QCOMPARE(books->at(key).Current, i);
    }
    QCOMPARE(controls.count(), 0);
    QTRY_COMPARE(controls.count(), 1);
    QCOMPARE(slider->value(), 4);
    pages->firstPage();
    QTRY_COMPARE(slider->value(), 1);
}

void ViewerTest::controlsDuringScroll()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ViewerProfile profile;
    BookProgressManager progress(nullptr, directory.filePath("progress.ini"));
    PageManager pages(nullptr, profile, progress);
    QSignalSpy changed(&pages, &PageManager::pageChanged);
    QVERIFY(pages.loadVolume(page(0)));
    QTRY_COMPARE(changed.count(), 1);
    changed.clear();

    QVERIFY(pages.nextPage());
    pages.pagePainted();
    QCoreApplication::sendPostedEvents(&pages, QEvent::MetaCall);
    QVERIFY(changed.isEmpty());
    // Simulate the timer falling between selection and paint. Publishing
    // must wait for the frame, but cannot slip another interval on each turn.
    QVERIFY(pages.nextPage());
    QTest::qWait(50);
    QVERIFY(changed.isEmpty());
    pages.pagePainted();
    QVERIFY(changed.isEmpty());
    QCoreApplication::sendPostedEvents(&pages, QEvent::MetaCall);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(pages.currentPage(), 2);
}

void ViewerTest::startupBeforeLayout()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto selected = directory.filePath("second.png");
    QVERIFY(QFile::copy(page(2), selected));
    QVERIFY(QFile::copy(page(1), directory.filePath("first.png")));
    auto *pool = QThreadPool::globalInstance();
    QVERIFY(pool->waitForDone(15000));
    const auto count = pool->maxThreadCount();
    pool->setMaxThreadCount(1);
    const auto restore = qScopeGuard([&] { pool->setMaxThreadCount(count); });
    ViewerProfile profile;
    BookProgressManager progress(nullptr, directory.filePath("progress.ini"));
    for (const auto effect : {qvEnums::CpuBicubic, qvEnums::CpuSpline16, qvEnums::CpuSpline36,
                               qvEnums::CpuLanczos3, qvEnums::CpuMks2021, qvEnums::CpuEwaLanczosSharp,
                               qvEnums::CpuEwaRobidouxSharp, qvEnums::CpuEwaMitchell, qvEnums::CpuArea, qvEnums::Bilinear}) {
        profile.shader.effect = effect;
        PageManager pages(nullptr, profile, progress);
        QVERIFY(!pages.prepareStartupImage(directory.path()));
        auto opening = pages.prepareStartupImage(selected);
        QVERIFY(opening);
        // No viewport exists yet. Require a completed source decode on
        // a single worker without pumping the GUI event loop.
        QVERIFY(pool->waitForDone(15000));
        QVERIFY(opening->job.isFinished());
        QSignalSpy changed(&pages, &PageManager::pageChanged);
        QSignalSpy displayed(&pages, &PageManager::firstImageReady);
        QSignalSpy visited(&pages, &PageManager::volumeVisited);
        connect(&pages, &PageManager::volumeVisited, &pages, [&](const QString &folder) {
            QCOMPARE(displayed.count(), 1);
            QVERIFY(changed.isEmpty());
            QCOMPARE(pages.size(), 0);
            QCOMPARE(folder, directory.path());
        });
        bool ordered = false;
        QString displayedPath;
        connect(&pages, &PageManager::firstImageReady, &pages, [&] {
            displayedPath = pages.currentPagePath();
            ordered = !pages.size() && pages.currentPageName() == "second.png" && changed.isEmpty();
        });
        pages.setViewportSize({420, 400});
        pages.watchImageOpen(std::move(*opening));
        QTRY_COMPARE(changed.count(), 1);
        QCOMPARE(displayed.count(), 1);
        QCOMPARE(visited.count(), 1);
        QVERIFY(ordered);
        QCOMPARE(displayedPath, QDir::toNativeSeparators(QFileInfo(selected).canonicalFilePath()));
        QCOMPARE(pages.currentPagePath(), displayedPath);
        QCOMPARE(pages.size(), 2);
        QCOMPARE(pages.currentPage(), 1);
        QCOMPARE(pages.currentPageName(), QString("second.png"));
        QCOMPARE(pages.currentPageContent().first().pixels.pixelColor(5, 200), pageColor(2));
        QVERIFY(pages.prevPage());
        QCOMPARE(pages.currentPageContent().first().pixels.pixelColor(5, 200), pageColor(1));
    }
}

void ViewerTest::staleFolderOpensImageFirst()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ViewerProfile profile;
    BookProgressManager progress(nullptr, directory.filePath("progress.ini"));
    PageManager pages(nullptr, profile, progress);
    const auto selected = directory.filePath("second.png");
    QVERIFY(QFile::copy(page(1), directory.filePath("first.png")));
    QVERIFY(QFile::copy(page(2), selected));
    QVERIFY(pages.loadVolume(directory.path()));
    QCOMPARE(pages.size(), 2);

    // Reopening an image should not wait for a stale listing to be sorted or rebuilt.
    QSignalSpy indexed(&pages, &PageManager::pageChanged);
    QSignalSpy displayed(&pages, &PageManager::firstImageReady);
    int expected = 2;
    const auto observer = connect(&pages, &PageManager::firstImageReady, &pages, [&] {
        QVERIFY(indexed.isEmpty());
        QCOMPARE(pages.size(), 0);
        QCOMPARE(pages.currentPageContent().first().pixels.pixelColor(5, 200), pageColor(expected));
    });
    profile.files.order = qvEnums::SortByFileNameDescending;
    QVERIFY(pages.loadVolume(selected));
    QVERIFY(pages.openingImage());
    QTRY_COMPARE(indexed.count(), 1);
    QCOMPARE(displayed.count(), 1);
    QCOMPARE(pages.currentPage(), 0);
    QCOMPARE(pages.currentPageName(), QString("second.png"));

    const auto added = directory.filePath("third.png");
    expected = 3;
    QVERIFY(QFile::copy(page(3), added));
    indexed.clear();
    QVERIFY(pages.loadVolume(added));
    QVERIFY(pages.openingImage());
    QTRY_COMPARE(indexed.count(), 1);
    QCOMPARE(displayed.count(), 2);
    QCOMPARE(pages.size(), 3);
    QCOMPARE(pages.currentPage(), 0);
    QCOMPARE(pages.currentPageName(), QString("third.png"));

    // A matching index can be used immediately. Folder controls still follow the paint.
    disconnect(observer);
    QSignalSpy activated(&pages, &PageManager::volumeChanged);
    connect(&pages, &PageManager::firstImageReady, &pages, [&] {
        QVERIFY(activated.isEmpty());
        QCOMPARE(pages.currentPage(), 1);
        QCOMPARE(pages.currentPageName(), QString("second.png"));
    });
    QVERIFY(pages.loadVolume(selected));
    QVERIFY(!pages.openingImage());
    QCOMPARE(displayed.count(), 3);
    QCOMPARE(activated.count(), 1);
}

void ViewerTest::fileReplacedDuringOpen()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ViewerProfile profile;
    BookProgressManager progress(nullptr, directory.filePath("progress.ini"));
    PageManager pages(nullptr, profile, progress);
    const auto path = directory.filePath("page.bmp");
    QImage original(300, 240, QImage::Format_RGB32);
    original.fill(Qt::red);
    QVERIFY(original.save(path));
    const auto size = QFileInfo(path).size();
    connect(&pages, &PageManager::firstImageReady, &pages, [&] {
        QCOMPARE(pages.currentPageContent().first().pixels.pixelColor(10, 10), QColor(Qt::red));
        original.fill(Qt::blue);
        QVERIFY(original.save(path));
        QCOMPARE(QFileInfo(path).size(), size);
        QVERIFY(QFile::copy(page(1), directory.filePath("after.png")));
    });
    QSignalSpy indexed(&pages, &PageManager::pageChanged);
    QVERIFY(pages.loadVolume(path));
    QTRY_VERIFY(!indexed.isEmpty());
    QCOMPARE(pages.size(), 2);
    QCOMPARE(pages.currentPageName(), QString("page.bmp"));
    QCOMPARE(pages.currentPageContent().first().pixels.pixelColor(10, 10), QColor(Qt::blue));
}

void ViewerTest::supersededOpen()
{
    std::stop_source cancelled;
    cancelled.request_stop();
    VolumeManagerBuilder builder(QFileInfo(page(0)).absolutePath(), volumeOptions());
    QVERIFY(!builder.buildForAssoc(QFileInfo(page(0)).fileName(), {}, {}, cancelled.get_token()));

    // A cache hit must take precedence over a previous open whose
    // result is still waiting for delivery on the UI thread.
    QVERIFY(QDir().mkpath("fixtures/other"));
    const auto other = root() + "/fixtures/other/late.png";
    QVERIFY(QFile::copy(page(7), other));
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    // Establish the cache hit independently of other tests' folder churn.
    QVERIFY(manager->loadVolume(QFileInfo(page(4)).absolutePath()));
    QSignalSpy changes(manager, &PageManager::volumeChanged);
    window->loadVolume(other);
    window->loadVolume(page(4));
    QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
    QCoreApplication::processEvents();
    QCOMPARE(changes.size(), 1);
    QCOMPARE(manager->currentPage(), 4);
    QCOMPARE(center(), pageColor(4));
    QTRY_VERIFY(window->windowTitle().contains(QFileInfo(page(4)).fileName()));
}

void ViewerTest::readerLifetime()
{
    const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.7z");
    QPointer<IFileLoader> owned;
    {
        VolumeManagerBuilder builder(src, volumeOptions());
        auto volume = builder.build(true);
        QVERIFY(volume);
        owned = volume->FileLoader();
        QVERIFY(owned);
        QCOMPARE(volume->size(), 12);
    }
    QVERIFY(!owned);
}

void ViewerTest::prefetchedBookOwnership()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.cbz");
    QThreadPool pool;
    auto future = QtConcurrent::run(&pool, [builder = VolumeManagerBuilder(src, volumeOptions())] {
        return builder.buildAsync(true);
    });
    QTRY_VERIFY(future.isFinished());
    std::unique_ptr<VolumeManager> volume(future.result());
    QVERIFY(volume);
    QCOMPARE(volume->thread(), pages->thread());
    QCOMPARE(volume->FileLoader()->thread(), pages->thread());
    QCOMPARE(volume->getIndexedImageContent(0).pixels.pixelColor(0, 0), pageColor(1));
}

void ViewerTest::prefetchOrder()
{
    const auto check = [](Prefetch mode, int capacity, std::initializer_list<int> order) {
        return std::ranges::equal(prefetchOffsets(mode, capacity), order);
    };
    QVERIFY(check(Prefetch::Normal, 6, {0, 1, 2, 3, -1, -2}));
    QVERIFY(check(Prefetch::Forward, 10, {8, 9, 0, 1, 2, 3, 4, 5, 6, 7}));
    QVERIFY(check(Prefetch::Backward, 10, {-7, -8, 0, 1, -1, -2, -3, -4, -5, -6}));
    QVERIFY(check(Prefetch::Backward, 1, {0}));
    QVERIFY(check(Prefetch::Jump, 4, {0, 1, 10, 11}));
    QVERIFY(check(Prefetch::Cover, 12, {0, 1}));
}

void ViewerTest::folderReadAhead()
{
    // At either end, spend unused slots on the reachable side. In the
    // middle keep both directions ready, including with a small cache.
    struct Window { int selected, capacity, first; };
    for (const auto [selected, capacity, first] : {Window{0, 12, 0}, Window{19, 12, 8},
                                                  Window{9, 6, 7}, Window{0, 22, 0}}) {
        auto options = volumeOptions();
        options.imageLimit = capacity;
        auto volume = VolumeManagerBuilder(QFileInfo(page(0)).absolutePath(), options).build(false);
        QVERIFY(volume);
        volume->prefetch(selected, Prefetch::Normal, {});
        QCOMPARE(volume->size(), 20);
        QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
        const int before = ViewerMetrics::ready.load();
        const int count = std::min(capacity, volume->size());
        for (int i = first; i < first + count; ++i) {
            const auto image = volume->getIndexedImageContent(i, VolumeManager::Read::Display);
            QCOMPARE(image.pixels.pixelColor(300, 450), pageColor(i));
            QCOMPARE(ViewerMetrics::ready.load() - before, i - first + 1);
        }
        if (count < volume->size()) {
            volume->getIndexedImageContent(first ? first - 1 : count, VolumeManager::Read::Display);
            QCOMPARE(ViewerMetrics::ready.load() - before, count);
        }
    }
}

void ViewerTest::rollingFolderCache()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(makeScrollingFolder(QDir(directory.path())));

    for (int capacity : {22, 6}) {
        auto options = volumeOptions();
        options.imageLimit = capacity;
        auto volume = VolumeManagerBuilder(directory.path(), options).build(false);
        QVERIFY(volume);
        volume->prefetch(0, Prefetch::Normal, {});
        for (int i = 1; i < 32; ++i)
            volume->prefetch(i, Prefetch::Forward, {});

        // Move through the middle, reverse twice. All shared pages must
        // keep their decoded storage, even across a direction change.
        QMap<int, qint64> previous;
        int position = 31;
        for (const int step : {1, 1, -1, -1, -1, 1, 1}) {
            position += step;
            volume->prefetch(position, step > 0 ? Prefetch::Forward : Prefetch::Backward, {});
            QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
            const int first = position - (capacity - 1) / 2;
            QMap<int, qint64> current;
            const int before = ViewerMetrics::ready.load();
            for (int i = first; i < first + capacity; ++i) {
                const auto image = volume->getIndexedImageContent(i, VolumeManager::Read::Display);
                QCOMPARE(image.pixels.pixelColor(300, 450), pageColor(i % 20));
                QCOMPARE(ViewerMetrics::ready.load() - before, i - first + 1);
                const auto key = image.pixels.cacheKey();
                if (previous.contains(i))
                    QCOMPARE(key, previous.value(i));
                current.insert(i, key);
            }
            previous = std::move(current);
        }
    }
}

void ViewerTest::imageCacheOrder()
{
    FutureCache<int> cache(2, false);
    cache.insert("A", QtFuture::makeReadyValueFuture(1));
    cache.insert("B", QtFuture::makeReadyValueFuture(2));
    QVERIFY(!cache.retain("absent"));
    QVERIFY(!cache.value("absent").isValid());
    QVERIFY(!cache.contains("absent"));
    QCOMPARE(cache.keys(), QStringList({"B", "A"}));
    cache.retain("A");
    cache.insert("C", QtFuture::makeReadyValueFuture(3));
    QCOMPARE(cache.keys(), QStringList({"C", "A"}));
    QCOMPARE(cache.value("A").result(), 1);
    QCOMPARE(cache.keys(), QStringList({"C", "A"}));
    cache.remove("C");
    cache.insert("A", QtFuture::makeReadyValueFuture(4));
    QCOMPARE(cache.keys(), QStringList({"A"}));
    QCOMPARE(cache.value("A").result(), 4);
}

void ViewerTest::cancelQueuedPages()
{
    // One busy thread keeps all four reads queued until the cache settles.
    QSemaphore unblock;
    QThreadPool pool;
    pool.setMaxThreadCount(1);
    pool.start([&] { unblock.acquire(); });
    std::atomic_int calls{0};
    const auto queue = [&] { return QtConcurrent::run(&pool, [&] { return ++calls; }); };
    FutureCache<int> cache(1, false);
    cache.insert("cleared", queue());
    cache.clear();
    cache.insert("evicted", queue());
    cache.insert("replaced", queue());
    cache.insert("replaced", queue());
    unblock.release();
    QVERIFY(pool.waitForDone(15000));
    QCOMPARE(calls.load(), 1);
    QCOMPARE(cache.value("replaced").result(), 1);
}

void ViewerTest::resumeSpread()
{
    auto volume = VolumeManagerBuilder(QFileInfo(page(0)).absolutePath(), volumeOptions()).build(false);
    QVERIFY(volume);
    const auto first = volume->getIndexedImageContent(4).pixels;
    const auto second = volume->getIndexedImageContent(5).pixels;
    QVERIFY(!first.isNull() && !second.isNull());
    volume->rememberPage(4);
    QCOMPARE(volume->bookmark(), std::optional<int>(4));
    volume->prefetch(4, Prefetch::Normal, {});
    QVERIFY(!volume->bookmark());
    QCOMPARE(volume->getIndexedImageContent(4).pixels.cacheKey(), first.cacheKey());
    QCOMPARE(volume->getIndexedImageContent(5).pixels.cacheKey(), second.cacheKey());
    volume->prefetch(6, Prefetch::Forward, {});
    QCOMPARE(volume->getIndexedImageContent(6).pixels.pixelColor(300, 450), pageColor(6));
}

void ViewerTest::cacheReplacement()
{
    OwnedFutureCache<QObject> cache(1);
    QPointer<QObject> old = new QObject(this);
    QPointer<QObject> current = new QObject(this);
    cache.insert("book", QtFuture::makeReadyValueFuture(old.data()));
    cache.insert("book", QtFuture::makeReadyValueFuture(current.data()));
    QVERIFY(!old);
    QVERIFY(current);
    cache.clear();
    QVERIFY(!current);
}

void ViewerTest::cacheEviction()
{
    OwnedFutureCache<QObject> cache(1);
    QPromise<QObject *> pending;
    pending.start();
    QPointer<QObject> first = new QObject;
    QPointer<QObject> second = new QObject;
    std::atomic_bool onOwner{false};
    connect(first, &QObject::destroyed, this, [&] {
        onOwner = QThread::currentThread() == thread();
    }, Qt::DirectConnection);
    cache.insert("A", pending.future());
    cache.insert("B", QtFuture::makeReadyValueFuture(second.data()));
    pending.addResult(first.data());
    pending.finish();
    cache.clear();
    QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
    QVERIFY(onOwner);
    QVERIFY(!first);
    QVERIFY(!second);
}

void ViewerTest::recursiveSwitch()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const auto recursive = qApp->profile().files.recursive;
    const auto restore = qScopeGuard([&] { qApp->profile().files.recursive = recursive; });
    qApp->profile().files.recursive = true;
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QString nested;
    for (int i = 0; i < 32; ++i) {
        nested += "x/";
        QVERIFY(dir.mkpath(nested));
        QVERIFY(QFile::copy(page(i % 20), dir.filePath(nested + "cover.png")));
    }
    const auto other = liveFolders.filePath("other-root");
    QVERIFY(QDir().mkpath(other));
    QVERIFY(QFile::copy(page(18), other + "/end.png"));
    QVERIFY(pages->loadVolume(dir.path()));
    QCOMPARE(pages->size(), 32);
    for (int i = 0; i < 31; ++i)
        QVERIFY(pages->nextPage());
    QTRY_COMPARE(center(), pageColor(11));
    for (int i = 0; i < 6; ++i) {
        QVERIFY(pages->loadVolume(dir.filePath(nested + "cover.png"), false));
        QVERIFY(pages->loadVolume(other));
    }
    QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
    QCoreApplication::processEvents();
    QCOMPARE(pages->size(), 1);
    QCOMPARE(pages->currentPageName(), QString("end.png"));
    QTRY_COMPARE(center(), pageColor(18));
}
