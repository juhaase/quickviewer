#include "tst_viewer.h"
#include "imageformats.h"
#include "catalog/catalogwindow.h"
#include "catalog/databasesettingdialog.h"
#include "catalog/managedatabasedialog.h"
#include "models/catalog/catalogtitle.h"
#include "models/catalog/volumescan.h"
#include <QImageReader>
#include <QSqlQuery>

using namespace ViewerFixtures;

void ViewerTest::catalogFormats()
{
    // The cover workers can discover installed readers concurrently.
    // Other classifiers must also work before any worker starts.
    QCOMPARE(ImageFormats::hint("cover.JPEG"), QByteArray("jpg"));
    QVERIFY(ImageFormats::hasRawMetadata("cover.NEF"));
    QCOMPARE(ImageFormats::hint("cover.png"), QByteArray("png"));
    QVERIFY(!ImageFormats::hasRawMetadata("cover.png"));
}

void ViewerTest::catalog()
{
    auto *manager = window->findChild<ThumbnailManager *>();
    QVERIFY(manager);
    CatalogRecord request{};
    request.name = "Verification";
    request.path = root() + "/fixtures/books";
    // Make more books than workers. Delayed jobs must retain their own paths
    // and volume IDs after the dispatch loop has moved to the next book.
    constexpr int books = 12;
    for (int i = 0; i < books; ++i) {
        const auto directory = request.path + "/" + QString::number(i);
        QVERIFY(QDir().mkpath(directory));
        QVERIFY(QFile::copy(page(i), directory + "/cover.png"));
    }
    if (functionalOnly) {
        // The edit, navigation and shutdown tests need a populated catalog.
        auto *job = manager->createCatalogAsync({request}, volumeOptions());
        QVERIFY(job);
        QTRY_VERIFY_WITH_TIMEOUT(job->isFinished(), 15000);
        QVERIFY(job->future().resultCount() == 1 && job->result().created);
        return;
    }
    auto *pool = QThreadPool::globalInstance();
    const int threads = pool->maxThreadCount();
    pool->setMaxThreadCount(3);
    const auto restoreThreads = qScopeGuard([&] { pool->setMaxThreadCount(threads); });
    QElapsedTimer clock;
    clock.start();
    auto *watcher = manager->idleCatalogWatcher();
    QVERIFY(watcher);
    QTimer poll;
    poll.setInterval(1);
    double last = 0, longest = 0;
    connect(&poll, &QTimer::timeout, &poll, [&] {
        const double elapsed = clock.nsecsElapsed() / 1e6;
        longest = qMax(longest, elapsed - last);
        last = elapsed;
    });
    connect(watcher, &QFutureWatcherBase::progressTextChanged, &poll, [&] {
        if (!measurements.contains("firstProgressMs"))
            measurements["firstProgressMs"] = clock.nsecsElapsed() / 1e6;
    });
    poll.start();
    QSignalSpy finished(watcher, &QFutureWatcherBase::finished);
    QCOMPARE(manager->createCatalogAsync({request}, volumeOptions()), watcher);
    QVERIFY(finished.wait(15000));
    poll.stop();
    const auto results = watcher->future().results();
    QCOMPARE(results.size(), 1);
    const auto catalog = results.first();
    const double elapsed = clock.nsecsElapsed() / 1e6;
    QVERIFY(catalog.created);
    QVERIFY(manager->catalogs().contains(catalog.id));
    const auto volumes = manager->volumes();
    QSet<int> seen;
    for (const auto &volume : volumes) {
        if (volume.thumbnail.isEmpty())
            continue;
        bool ok;
        const int index = QFileInfo(volume.path).fileName().toInt(&ok);
        QVERIFY2(ok, qPrintable(volume.path));
        const auto cover = QImage::fromData(volume.thumbnail);
        QVERIFY(!cover.isNull());
        if (seen.isEmpty())
            measurements["firstThumbnailMs"] = clock.nsecsElapsed() / 1e6;
        QCOMPARE(volume.catalogId, catalog.id);
        const auto color = cover.pixelColor(cover.rect().center());
        QVERIFY(qAbs(color.red() - pageColor(index).red()) <= 3);
        seen.insert(index);
    }
    QCOMPARE(seen.size(), books);
    QVERIFY2(measurements["firstThumbnailMs"].toDouble(-1) >= elapsed,
             "A usable cover must come from the completed catalog");
    measurements["catalogMs"] = elapsed;
    measurements["catalogEventGapMs"] = qMax(longest, elapsed - last);
    measurements["covers"] = seen.size();
    measurements["volumes"] = volumes.size();
#ifdef QV_PROFILE_VIEWER
    recordStages("index");
#endif

    // Request cancellation while covers are still queued. Wait for the
    // future to finish and for child jobs to drain before checking state.
    request.name = "Cancel";
    const auto count = manager->catalogs().size();
    QSignalSpy stopped(watcher, &QFutureWatcherBase::finished);
    QCOMPARE(manager->createCatalogAsync({request}, volumeOptions()), watcher);
    clock.restart();
    manager->cancelCreateCatalogAsync();
    QVERIFY(stopped.wait(15000));
    QVERIFY(watcher->isCanceled());
    QVERIFY(pool->waitForDone(15000));
    measurements["cancelMs"] = clock.nsecsElapsed() / 1e6;
    QCOMPARE(manager->catalogs().size(), count);
}

void ViewerTest::catalogTitle()
{
    const auto empty = CatalogTitle::parse({});
    QVERIFY(empty.name.isEmpty() && empty.tags.isEmpty());
    const auto title = CatalogTitle::parse(u"  [絵] Chapter #7 (2024) (Color)  ");
    QCOMPARE(title.name, QString("[絵] Chapter #7"));
    QCOMPARE(title.tags.size(), 3);
    QCOMPARE(title.tags.first().name, QString("絵"));
    QCOMPARE(title.tags.first().kind, TagKind::Publisher);
    QCOMPARE(title.tags.at(1).name, QString("2024"));
    QCOMPARE(title.tags.last().name, QString("Color"));
    QCOMPARE(title.tags.last().kind, TagKind::Label);
}

void ViewerTest::catalogScan()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QDir root(directory.path());
    QVERIFY(root.mkpath("book 10"));
    QVERIFY(root.mkpath("book 2"));
    QVERIFY(writeBytes(root.filePath("00.jpg"), "incomplete"));
    QVERIFY(QFile::copy(page(1), root.filePath("01.png")));
    QVERIFY(QFile::copy(page(2), root.filePath("02.png")));
    QVERIFY(QFile::copy(qEnvironmentVariable("QV_TEST_ZIP"), root.filePath("archive.zip")));

    const auto scan = VolumeScan::read(root.path(), volumeOptions());
    QCOMPARE(scan.children, QStringList({"book 2", "book 10", "archive.zip"}));
    QCOMPARE(scan.cover.filename, QString("01.png"));
    QCOMPARE(scan.cover.imageSize, QImageReader(page(1)).size());
    const auto thumbnail = QImage::fromData(scan.cover.jpeg);
    QVERIFY(!thumbnail.isNull());
    QCOMPARE(thumbnail.size(), scan.cover.thumbnailSize);
    QCOMPARE(thumbnail.width(), 96);
}

void ViewerTest::catalogBatchSnapshots()
{
    QTemporaryDir rootDir;
    QVERIFY(rootDir.isValid());
    const QDir root(rootDir.path());
    const QString first = "[Studio(Mai)] 空 (Travel)";
    const QString last = "# [Daily] [Press(Sam)] Part 2 (Digital)";
    QVERIFY(root.mkpath(first));
    QVERIFY(root.mkpath(last));
    auto request = [&](const QString &name) {
        CatalogRecord record{};
        record.name = name;
        record.path = root.filePath(name);
        return record;
    };
    ThumbnailManager manager(nullptr, root.filePath("catalog.db"));
    QVERIFY(manager.volumes().isEmpty());
    auto *job = manager.idleCatalogWatcher();
    QVERIFY(job);
    QSignalSpy created(&manager, &ThumbnailManager::catalogCreated);
    QSignalSpy finished(job, &QFutureWatcherBase::finished);
    QCOMPARE(manager.createCatalogAsync({request(first), request("missing"), request(last)}, volumeOptions()), job);
    manager.volumes(); // An intermediate snapshot must not mask either commit.
    QVERIFY(!finished.isEmpty() || finished.wait(15000));
    const auto batch = job->future().results();
    QCOMPARE(batch.size(), 3);
    QVERIFY(batch.at(0).created && !batch.at(1).created && batch.at(2).created);
    QCOMPARE(created.size(), 2);
    QCOMPARE(job->progressValue(), job->progressMaximum());
    const auto snapshot = manager.volumes();
    QCOMPARE(snapshot.size(), 2);
    QMap<QString, QString> titles;
    QMap<QString, int> tags;
    for (const auto &volume : snapshot) {
        titles.insert(volume.fileName, volume.title);
        for (const auto &tag : manager.tagsForVolume(volume.id))
            tags.insert(tag.name, static_cast<int>(tag.kind));
    }
    QCOMPARE(titles.value(first), QString("[Studio(Mai)] 空"));
    QCOMPARE(titles.value(last), QString("[Press(Sam)] Part 2"));
    const QMap<QString, int> expected{{"Studio", 2}, {"Mai", 3}, {"Studio(Mai)", 1}, {"Travel", 0},
                                      {"Daily", 0}, {"Press", 2}, {"Sam", 3}, {"Press(Sam)", 1}, {"Digital", 0}};
    QCOMPARE(tags, expected);
    QVERIFY(manager.deleteCatalog(batch.first().id));
    QCOMPARE(manager.volumes().size(), 1);
    QCOMPARE(snapshot.size(), 2);
    QVERIFY(manager.deleteAllCatalogs());
    QVERIFY(manager.volumes().isEmpty());
}

void ViewerTest::catalogHierarchy()
{
    auto *manager = window->findChild<ThumbnailManager *>();
    QVERIFY(manager);
    const auto initial = manager->volumes().size();
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(dir.mkpath("series/book (travel)"));
    QVERIFY(dir.mkpath("series/book2 (travel)"));
    QVERIFY(writeBytes(dir.filePath("series/book (travel)/00.jpg"), "incomplete"));
    QVERIFY(writeBytes(dir.filePath("series/book (travel)/01.jpg"), taggedJpeg(6)));
    // A catalog cover can still be read when its suffix is inaccurate.
    QVERIFY(QFile::copy(page(1), dir.filePath("series/book2 (travel)/02.jpg")));
    const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.7z");
    QVERIFY(QFile::copy(src, dir.filePath("series/nested.7z")));
    CatalogRecord request{};
    request.name = "Hierarchy";
    request.path = dir.path();
    auto *job = indexCatalog(manager, request);
    QVERIFY(job);
    const auto record = job->result();
    QVERIFY(record.created);
    const auto cleanup = qScopeGuard([&] { manager->deleteCatalog(record.id); });

    const auto remove = qScopeGuard([] { QSqlDatabase::removeDatabase("catalog-check"); });
    auto db = QSqlDatabase::addDatabase("QSQLITE", "catalog-check");
    db.setDatabaseName(qApp->catalogDatabasePath());
    QVERIFY(db.open());
    QSqlQuery check(db);
    QVERIFY(check.exec(QString("SELECT count(*) FROM t_volumes v "
        "JOIN t_volumes p ON v.parent_id=p.id AND p.realname='series' "
        "JOIN t_files f ON f.id=v.frontpage_id AND f.volume_id=v.id AND f.created_at IS NOT NULL "
        "JOIN t_fileorders o ON o.id=f.id AND o.volume_id=v.id "
        "JOIN t_thumbnails t ON t.id=f.thumb_id AND t.id=v.thumb_id "
        "WHERE v.catalog_id=%1").arg(record.id)));
    QVERIFY(check.next());
    QCOMPARE(check.value(0).toInt(), 3);
    check.finish();
    QCOMPARE(manager->volumes().size(), initial + 5);
    const auto base = manager->catalogs().value(record.id).baseVolumeId;
    QVERIFY(base > 0);
    QCOMPARE(record.baseVolumeId, base);
    int oriented = 0;
    for (const auto &volume : manager->volumes()) {
        if (volume.fileName == "series")
            QCOMPARE(volume.parentId, base);
        if (volume.fileName == "book (travel)") {
            QCOMPARE(volume.catalogId, record.id);
            QVERIFY(volume.thumbnailId > 0);
            const auto thumb = QImage::fromData(volume.thumbnail);
            QVERIFY(thumb.height() > thumb.width());
            ++oriented;
        }
    }
    QCOMPARE(oriented, 1);
    const auto tags = manager->tagsByCount();
    QVERIFY(!tags.isEmpty());
    QCOMPARE(tags.first().name, QString("travel"));
    QCOMPARE(tags.first().count, 2);
}

void ViewerTest::missingCatalogRoot()
{
    auto *manager = window->findChild<ThumbnailManager *>();
    QVERIFY(manager);
    const auto initial = manager->catalogs().size();
    CatalogRecord missing{};
    missing.name = "Unavailable";
    missing.path = liveFolders.filePath("absent");
    QSignalSpy created(manager, &ThumbnailManager::catalogCreated);
    auto *job = indexCatalog(manager, missing);
    QVERIFY(job);
    const auto records = job->future().results();
    QCOMPARE(records.size(), 1);
    QVERIFY(!records.first().created);
    QCOMPARE(created.size(), 0);
    QCOMPARE(manager->catalogs().size(), initial);
}

void ViewerTest::catalogSerialRollback()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QDir root(directory.path());
    QVERIFY(root.mkpath("first (Blue)/stop"));
    QVERIFY(root.mkpath("second (Blue)/child"));
    QVERIFY(QFile::copy(page(1), root.filePath("second (Blue)/child/cover.png")));
    const auto path = root.filePath("books.db");
    ThumbnailManager manager(nullptr, path);
    const auto remove = qScopeGuard([] { QSqlDatabase::removeDatabase("catalog-batch"); });
    auto db = QSqlDatabase::addDatabase("QSQLITE", "catalog-batch");
    db.setDatabaseName(path);
    QVERIFY(db.open());
    QSqlQuery query(db);
    // Roll back after the first tag ID has been allocated. The second
    // transaction must resolve that same tag against committed data.
    QVERIFY(query.exec("CREATE TRIGGER stop_child BEFORE INSERT ON t_volumes WHEN NEW.realname='stop' "
                       "BEGIN SELECT RAISE(ABORT, 'child interrupted'); END"));

    auto *pool = QThreadPool::globalInstance();
    const int threads = pool->maxThreadCount();
    const auto restore = qScopeGuard([&] { pool->setMaxThreadCount(threads); });
    pool->setMaxThreadCount(1);
    const CatalogRecord first{.name = "first", .path = root.filePath("first (Blue)")};
    const CatalogRecord second{.name = "second", .path = root.filePath("second (Blue)")};
    QSignalSpy created(&manager, &ThumbnailManager::catalogCreated);
    auto *job = manager.idleCatalogWatcher();
    QVERIFY(job);
    QSignalSpy finished(job, &QFutureWatcherBase::finished);
    QCOMPARE(manager.createCatalogAsync({first, second}, volumeOptions()), job);
    QVERIFY(!finished.isEmpty() || finished.wait(15000));
    const auto batch = job->future().results();
    QCOMPARE(batch.size(), 2);
    QVERIFY(!batch.first().created && batch.last().created);
    QCOMPARE(created.size(), 1);
    QCOMPARE(manager.catalogs().size(), 1);
    QCOMPARE(manager.volumes().size(), 2);
    const auto tags = manager.tagsForVolume(batch.last().baseVolumeId);
    QCOMPARE(tags.size(), 1);
    QCOMPARE(tags.first().name, QString("Blue"));
    QCOMPARE(job->progressValue(), job->progressMaximum());
}

void ViewerTest::catalogOrderFailure()
{
    auto *manager = window->findChild<ThumbnailManager *>();
    QVERIFY(manager);
    const auto initial = manager->catalogs().size();
    const auto remove = qScopeGuard([] { QSqlDatabase::removeDatabase("order-check"); });
    auto db = QSqlDatabase::addDatabase("QSQLITE", "order-check");
    db.setDatabaseName(qApp->catalogDatabasePath());
    QVERIFY(db.open());
    QSqlQuery query(db);
    // Interrupt the final step of an otherwise valid catalog in the disposable profile.
    QVERIFY(query.exec("CREATE TRIGGER stop_order BEFORE INSERT ON t_volumeorders "
                       "BEGIN SELECT RAISE(ABORT, 'ordering interrupted'); END"));
    const auto undo = qScopeGuard([&] { query.exec("DROP TRIGGER stop_order"); });
    CatalogRecord request{};
    request.name = "Interrupted";
    request.path = root() + "/fixtures/books";
    auto *job = indexCatalog(manager, request);
    QVERIFY(job);
    const auto records = job->future().results();
    QCOMPARE(records.size(), 1);
    QVERIFY(!records.first().created);
    QCOMPARE(manager->catalogs().size(), initial);
    QVERIFY(query.exec("SELECT (SELECT COUNT(*) FROM t_volumes) - COUNT(*) FROM t_volumeorders"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 0);
}

void ViewerTest::catalogShutdown()
{
    const auto path = liveFolders.filePath("local-catalog.db");
    QVERIFY(!QFileInfo::exists(path));
    const auto remove = qScopeGuard([] { QSqlDatabase::removeDatabase("catalog-lock"); });
    auto db = QSqlDatabase::addDatabase("QSQLITE", "catalog-lock");
    db.setDatabaseName(path);
    QVERIFY(db.open());
    const auto connections = QSqlDatabase::connectionNames().size();
    QSqlQuery lock(db);
    CatalogRecord request{};
    request.name = "Books";
    request.path = root() + "/fixtures/books";
    {
        ThumbnailManager manager(nullptr, path);
        auto *empty = manager.createCatalogAsync({}, volumeOptions());
        QVERIFY(empty);
        QTRY_VERIFY(empty->isFinished());
        QVERIFY(empty->future().results().isEmpty());
        QVERIFY(manager.volumes().isEmpty());
        QVERIFY(lock.exec("BEGIN EXCLUSIVE"));
        auto *job = manager.createCatalogAsync({request}, volumeOptions());
        QVERIFY(job);
        QVERIFY(!manager.idleCatalogWatcher());
        QVERIFY(!manager.createCatalogAsync({request}, volumeOptions()));
        bool released = false;
        QTimer::singleShot(150, &manager, [&] { released = lock.exec("COMMIT"); });
        QTRY_VERIFY_WITH_TIMEOUT(job->isFinished(), 10000);
        QVERIFY(released);
        QVERIFY(job->result().created);
        QCOMPARE(manager.volumes().size(), 13);
        QVERIFY(lock.exec("CREATE TRIGGER stop_delete BEFORE DELETE ON t_volumes "
                          "BEGIN SELECT RAISE(ABORT, 'delete interrupted'); END"));
        QVERIFY(!manager.deleteCatalog(job->result().id));
        QVERIFY(lock.exec("DROP TRIGGER stop_delete"));
        QVERIFY(lock.exec("SELECT COUNT(*) FROM t_thumbnails"));
        QVERIFY(lock.next());
        QCOMPARE(lock.value(0).toInt(), 12);
        lock.finish();
        QVERIFY(manager.deleteAllCatalogs());
        QVERIFY(manager.volumes().isEmpty());
    }
    QCOMPARE(QSqlDatabase::connectionNames().size(), connections);

    QFuture<CatalogRecord> active;
    {
        ThumbnailManager manager(nullptr, path);
        QList<CatalogRecord> batch;
        for (int i = 0; i < 10; ++i)
            batch.append(request);
        auto *job = manager.idleCatalogWatcher();
        QVERIFY(job);
        QSignalSpy started(job, &QFutureWatcherBase::progressRangeChanged);
        QCOMPARE(manager.createCatalogAsync(batch, volumeOptions()), job);
        active = job->future();
        QVERIFY(started.wait(15000));
        QVERIFY(job->isRunning());
        manager.volumes();
    }
    QVERIFY(active.isFinished());
    QVERIFY(active.isCanceled());
    QCOMPARE(QSqlDatabase::connectionNames().size(), connections);
    QVERIFY(lock.exec("SELECT (SELECT COUNT(*) FROM t_volumes) - COUNT(*) FROM t_volumeorders"));
    QVERIFY(lock.next());
    QCOMPARE(lock.value(0).toInt(), 0);
}

void ViewerTest::catalogDrop()
{
    DatabaseSettingDialog settings;
    settings.setForEditing(false);
    QMimeData data;
    const QString path = root() + "/fixtures/books";
    data.setUrls({QUrl::fromLocalFile(path)});
    QDropEvent event(QPoint(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    settings.dropEvent(&event);
    QCOMPARE(QDir::fromNativeSeparators(settings.path()), path);
    QCOMPARE(settings.name(), QString("books"));
}

void ViewerTest::pendingCatalogEdit()
{
    auto *manager = window->findChild<ThumbnailManager *>();
    QVERIFY(manager);
    const auto saved = manager->catalogs();
    QVERIFY(saved.contains(1));
    ManageDatabaseDialog dialog;
    dialog.setThumbnailManager(manager);
    QMimeData data;
    data.setUrls({QUrl::fromLocalFile(root() + "/fixtures"),
                  QUrl::fromLocalFile(root() + "/fixtures/books")});
    QDropEvent event(QPoint(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    dialog.dropEvent(&event);
    auto *tree = dialog.findChild<QTreeWidget *>("treeWidget");
    QVERIFY(tree);
    auto pending = tree->findItems("* books", Qt::MatchExactly);
    QCOMPARE(pending.size(), 1);
    tree->setCurrentItem(pending.first());
    QTimer::singleShot(0, &dialog, [&] {
        auto *editor = dialog.findChild<DatabaseSettingDialog *>();
        if (editor) {
            editor->findChild<QLineEdit *>("nameEdit")->setText("New queue entry");
            editor->accept();
        }
    });
    dialog.onEditButton_clicked();
    QCOMPARE(manager->catalogs().value(1).name, saved.value(1).name);
    QCOMPARE(tree->findItems("* New queue entry", Qt::MatchExactly).size(), 1);
}

void ViewerTest::catalogRetry()
{
    auto *manager = window->findChild<ThumbnailManager *>();
    QVERIFY(manager);
    const auto saved = manager->catalogs().size();
    ManageDatabaseDialog dialog;
    dialog.setThumbnailManager(manager);
    QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    QMimeData data;
    data.setUrls({QUrl::fromLocalFile(folder.path())});
    QDropEvent event(QPoint(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    dialog.dropEvent(&event);
    dialog.show();
    auto *button = dialog.findChild<QPushButton *>("cancelButton");
    QVERIFY(button && button->isVisible());
    QList<QMessageBox::Icon> messages;
    QTimer answer;
    connect(&answer, &QTimer::timeout, &dialog, [&] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            messages.append(box->icon());
            box->accept();
        }
    });
    answer.start(5);
    QVERIFY(QDir().rmdir(folder.path()));
    button->click();
    QTRY_COMPARE(messages.size(), 1);
    QCOMPARE(messages.first(), QMessageBox::Warning);
    QVERIFY(button->isEnabled() && button->isVisible());
    QCOMPARE(manager->catalogs().size(), saved);
    QVERIFY(folder.mkpath("."));
    QVERIFY(QFile::copy(page(0), folder.filePath("cover.png")));
    button->click();
    dialog.reject();
    QVERIFY(!button->isEnabled());
    QTRY_COMPARE(messages.size(), 2);
    QCOMPARE(manager->catalogs().size(), saved);
    QVERIFY(button->isEnabled() && button->isVisible());
    button->click();
    QTRY_COMPARE(messages.size(), 3);
    QCOMPARE(messages.last(), QMessageBox::Information);
    QCOMPARE(manager->catalogs().size(), saved + 1);
    QVERIFY(!button->isVisible());
    dialog.reject();
}

void ViewerTest::catalogControls_data()
{
    QTest::addColumn<QString>("control");
    for (const auto *name : {"management", "main-mode", "panel-mode", "search"})
        QTest::newRow(name) << QString(name);
}

void ViewerTest::catalogControls()
{
    QFETCH(QString, control);
    auto &settings = qApp->profile().catalog;
    const auto saved = settings;
    const auto startup = qApp->profile().window.startupPanel;
    auto *manager = window->findChild<ThumbnailManager *>();
    QVERIFY(manager);
    auto *searchOption = action("actionSearchTitleWithOptions");
    auto *listAction = action("actionCatalogViewList");
    auto *iconAction = action("actionCatalogViewIcon");
    auto *plainAction = action("actionCatalogViewIconNoText");
    QVERIFY(searchOption && listAction && iconAction && plainAction);
    QTemporaryDir directory;
    int temporaryId = 0;
    const auto restore = qScopeGuard([&] {
        window->closeAllDockedWindow();
        if (temporaryId)
            manager->deleteCatalog(temporaryId);
        settings = saved;
        searchOption->setChecked(saved.searchTitleWithOptions);
        listAction->setChecked(saved.viewMode == qvEnums::List);
        iconAction->setChecked(saved.viewMode == qvEnums::Icon);
        plainAction->setChecked(saved.viewMode == qvEnums::IconNoText);
        qApp->profile().window.startupPanel = startup;
    });
    if (control == "search") {
        const auto path = directory.filePath("Book (filterpin)");
        QVERIFY(directory.isValid() && QDir().mkpath(path));
        QVERIFY(QFile::copy(page(1), QDir(path).filePath("cover.png")));
        auto *job = indexCatalog(manager, {.name = "Search", .path = path});
        QVERIFY(job && job->result().created);
        temporaryId = job->result().id;
        if (searchOption->isChecked())
            searchOption->trigger();
    }
    iconAction->trigger();
    window->createCatalogWindow(true);
    auto *catalog = window->findChild<CatalogWindow *>();
    QVERIFY(catalog);
    auto *list = catalog->findChild<QListView *>("volumeList");
    QVERIFY(list);
    if (control == "management") {
        auto *manage = catalog->findChild<QAction *>("actionManageCatalogs");
        QVERIFY(manage);
        bool opened = false;
        QObject context;
        QTimer::singleShot(0, &context, [&] {
            if (auto *dialog = qobject_cast<ManageDatabaseDialog *>(QApplication::activeModalWidget())) {
                opened = true;
                dialog->reject();
            }
        });
        manage->trigger();
        QVERIFY(opened);
        QCOMPARE(settings.viewMode, qvEnums::Icon);
    } else if (control == "main-mode") {
        listAction->trigger();
        QCOMPARE(list->viewMode(), QListView::ListMode);
        QCOMPARE(list->gridSize(), list->model()->index(0, 0).data(Qt::SizeHintRole).toSize());
        auto *local = catalog->findChild<QAction *>("actionFolderViewList");
        QVERIFY(local && local->isChecked());
    } else if (control == "panel-mode") {
        auto *local = catalog->findChild<QAction *>("actionFolderViewIconNoText");
        QVERIFY(local);
        local->trigger();
        QCOMPARE(settings.viewMode, qvEnums::IconNoText);
        QVERIFY(plainAction->isChecked());
    } else {
        auto *search = catalog->findChild<QComboBox *>("searchCombo");
        QVERIFY(search);
        search->setEditText("FILTERPIN -missing");
        QCOMPARE(list->model()->rowCount(), 1);
        searchOption->trigger();
        QCOMPARE(list->model()->rowCount(), 0);
        searchOption->trigger();
        QCOMPARE(list->model()->rowCount(), 1);
    }
}

void ViewerTest::catalogNavigation()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    const auto mode = qApp->profile().catalog.viewMode;
    const auto restore = qScopeGuard([&] {
        window->closeAllDockedWindow();
        action("actionSortByFileName")->trigger();
        qApp->profile().catalog.viewMode = mode;
    });
    action("actionSortByFileNameDescending")->trigger();
    window->createCatalogWindow(true);
    auto *catalog = window->findChild<CatalogWindow *>();
    QVERIFY(catalog);
    auto *listAction = catalog->findChild<QAction *>("actionFolderViewList");
    QVERIFY(listAction);
    listAction->trigger();
    auto *search = catalog->findChild<QComboBox *>("searchCombo");
    auto *list = catalog->findChild<QListView *>("volumeList");
    QVERIFY(search && list);
    auto *model = list->model();
    QVERIFY(model->rowCount() >= 13);
    search->setEditText("book.7z");
    catalog->onLineEdit_editingFinished();
    QCOMPARE(model->rowCount(), 1);
    QPersistentModelIndex book(model->index(0, 0));
    QVERIFY(book.isValid());
    catalog->on_itemDoubleClicked(book);
    QTRY_COMPARE(center(), pageColor(12));
    action("actionNextPage")->trigger();
    QTRY_COMPARE(center(), pageColor(11));
    QCOMPARE(model->rowCount(book), 0);
    QVERIFY(!model->index(0, 1).isValid());
    QVERIFY(!model->index(-1, 0).isValid());
    search->setEditText("no such title");
    catalog->onLineEdit_editingFinished();
    QVERIFY(!book.isValid());
    QCOMPARE(model->rowCount(), 0);
    catalog->on_itemDoubleClicked({});
    search->clearEditText();
    catalog->onLineEdit_editingFinished();
    QVERIFY(model->rowCount() >= 13);
}
