#include "tst_viewer.h"
#include "folderwindow.h"
#include "fileoperator.h"
#include "renamedialog.h"
#include <QSaveFile>
#include <qt_windows.h>

using namespace ViewerFixtures;

void ViewerTest::liveFolderEdits()
{
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && dir.mkpath("."));
    const auto first = dir.filePath("b.png");
    const auto second = dir.filePath("c.png");
    QVERIFY(QFile::copy(page(1), first));
    QVERIFY(QFile::copy(page(2), second));
    window->loadVolume(first);
    QTRY_COMPARE(center(), pageColor(1));

    // Overwrite the displayed file in place, then replace a prefetched
    // neighbor using the temporary-file-and-rename pattern editors use.
    QFile changed(page(3));
    QVERIFY(changed.open(QIODevice::ReadOnly));
    QVERIFY(writeBytes(first, changed.readAll()));
    QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(3), 2500);
    QSaveFile replacement(second);
    QVERIFY(replacement.open(QIODevice::WriteOnly));
    QVERIFY(QImage(page(4)).save(&replacement, "PNG"));
    QVERIFY(replacement.commit());
    QVERIFY(manager->nextPage());
    QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(4), 2500);
    QCOMPARE(manager->currentPageName(), QString("c.png"));
}

void ViewerTest::liveFolderMembership()
{
    auto *manager = window->findChild<PageManager *>();
    auto *slider = window->findChild<QSlider *>("pageSlider");
    QVERIFY(manager && slider);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && dir.mkpath("."));
    const auto first = dir.filePath("1.png");
    const auto middle = dir.filePath("2.png");
    const auto last = dir.filePath("10.png");
    QVERIFY(QFile::copy(page(2), middle));
    QVERIFY(manager->loadVolume(dir.path()));
    QTRY_COMPARE(center(), pageColor(2));
    QSignalSpy cleared(manager, &PageManager::pagesCleared);
    QVERIFY(QFile::copy(page(1), first));
    QVERIFY(QFile::copy(page(10), last));
    QTRY_COMPARE_WITH_TIMEOUT(manager->size(), 3, 2500);
    QCOMPARE(manager->currentPage(), 1);
    QCOMPARE(manager->currentPageName(), QString("2.png"));
    QCOMPARE(slider->value(), 2);
    QCOMPARE(slider->maximum(), 3);
    QCOMPARE(cleared.size(), 0); // Keep the frame and pan position.
    QCOMPARE(center(), pageColor(2));

    // Moving the current file away selects the next surviving file.
    QVERIFY(QDir(dir.path()).mkdir("out"));
    QVERIFY(QFile::rename(middle, dir.filePath("out/2.png")));
    QTRY_COMPARE_WITH_TIMEOUT(manager->size(), 2, 2500);
    QTRY_COMPARE(center(), pageColor(10));
    QVERIFY(QFile::remove(last));
    QTRY_COMPARE(center(), pageColor(1));
    QVERIFY(QFile::remove(first));
    QTRY_COMPARE_WITH_TIMEOUT(manager->size(), 0, 2500);
    QCOMPARE(manager->currentPageCount(), 0);
    QVERIFY(manager->currentPagePath().isEmpty());
    QVERIFY(!manager->nextPage());
    QVERIFY(!manager->prevPage());
    QVERIFY(view->scene()->items().isEmpty());
    QVERIFY(QFile::copy(page(6), first));
    QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(6), 2500);
    QCOMPARE(manager->size(), 1);
    QCOMPARE(manager->currentPage(), 0);
}

void ViewerTest::removedBeforeNotification()
{
    const auto effect = qApp->profile().shader.effect;
    auto restore = qScopeGuard([&] { qApp->profile().shader.effect = effect; });
    qApp->profile().shader.effect = qvEnums::CpuMks2021;
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && dir.mkpath("."));
    for (int i = 0; i < 20; ++i)
        QVERIFY(QFile::copy(page(i), dir.filePath(QFileInfo(page(i)).fileName())));
    QVERIFY(manager->loadVolume(dir.path()));
    QTRY_COMPARE(center(), pageColor(0));

    // Jump beyond prefetch before any directory notification can run.
    QVERIFY(QFile::remove(dir.filePath("14.png")));
    QElapsedTimer timer;
    timer.start();
    manager->selectPage(14);
    QVERIFY2(timer.elapsed() < 1500, "Missing file blocked navigation");
    QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(15), 2500);
    QTRY_COMPARE(manager->size(), 19);
    QCOMPARE(manager->currentPageName(), QString("15.png"));
    QVERIFY(QFile::remove(dir.filePath("16.png")));
    QVERIFY(manager->nextPage());
    QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(17), 2500);
    QCOMPARE(manager->currentPageName(), QString("17.png"));
}

void ViewerTest::refreshedSpread()
{
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    const auto dual = qApp->profile().view.dual;
    const auto firstAlone = qApp->profile().view.coverAlone;
    const auto split = qApp->profile().view.splitWide;
    auto restore = qScopeGuard([&] {
        qApp->profile().view.dual = dual;
        qApp->profile().view.coverAlone = firstAlone;
        qApp->profile().view.splitWide = split;
    });
    qApp->profile().view.dual = true;
    qApp->profile().view.coverAlone = false;
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && dir.mkpath("."));
    const auto first = dir.filePath("first.png");
    const auto second = dir.filePath("second.png");
    QVERIFY(QFile::copy(page(1), first));
    QVERIFY(manager->loadVolume(dir.path()));
    QCOMPARE(manager->currentPageCount(), 1);
    QVERIFY(QFile::copy(page(2), second));
    QTRY_COMPARE(manager->currentPageCount(), 2);
    QCOMPARE(manager->currentPageContent().last().path, QString("second.png"));
    QFile changed(page(3));
    QVERIFY(changed.open(QIODevice::ReadOnly));
    QVERIFY(writeBytes(second, changed.readAll()));
    QTRY_COMPARE(manager->currentPageContent().last().pixels.pixelColor(300, 450), pageColor(3));
    QVERIFY(QFile::remove(first));
    QVERIFY(QFile::remove(second));
    QTRY_COMPARE(manager->currentPageCount(), 0);
    qApp->profile().view.splitWide = true;
    action("actionNextPage")->trigger();
    action("actionPrevPage")->trigger();
    QCOMPARE(manager->currentPage(), 0);
    QVERIFY(QFile::copy(page(2), second));
    QTRY_COMPARE(manager->currentPageCount(), 1);
    QCOMPARE(manager->currentPage(), 0);
}

void ViewerTest::liveNestedFolder()
{
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    const auto recursive = qApp->profile().files.recursive;
    const auto order = qApp->profile().files.order;
    auto restore = qScopeGuard([&] {
        qApp->profile().files.recursive = recursive;
        qApp->profile().files.order = order;
    });
    qApp->profile().files.recursive = true;
    qApp->profile().files.order = qvEnums::SortByFileNameDescending;
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && dir.mkpath("."));
    QVERIFY(QDir(dir.path()).mkpath("sub/empty"));
    QVERIFY(QFile::copy(page(0), dir.filePath("0.png")));
    QVERIFY(manager->loadVolume(dir.path()));
    QCOMPARE(manager->size(), 1);
    QVERIFY(QFile::copy(page(1), dir.filePath("sub/empty/1.png")));
    QTRY_COMPARE(manager->size(), 2);
    QCOMPARE(manager->currentPage(), 1);
    manager->firstPage();
    QTRY_COMPARE(center(), pageColor(1));
    QVERIFY(QDir(dir.path()).mkdir("new"));
    QVERIFY(QFile::copy(page(2), dir.filePath("new/2.png")));
    QTRY_COMPARE(manager->size(), 3);
    QVERIFY(QFile::remove(dir.filePath("sub/empty/1.png")));
    QTRY_COMPARE(manager->size(), 2);
    QTRY_COMPARE(center(), pageColor(2));
}

void ViewerTest::openNewFileWithoutWaiting()
{
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && dir.mkpath("."));
    QVERIFY(QFile::copy(page(0), dir.filePath("0.png")));
    QVERIFY(manager->loadVolume(dir.path()));
    QTRY_COMPARE(center(), pageColor(0));
    const auto added = dir.filePath("new.png");
    QVERIFY(QFile::copy(page(9), added));
    window->loadVolume(added);
    QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(9), 1500);
    QCOMPARE(manager->currentPageName(), QString("new.png"));
    // The preview can beat the index worker. Keep the display deadline
    // independent and verify that indexing preserves the requested image.
    QTRY_COMPARE_WITH_TIMEOUT(manager->size(), 2, 1500);
    QCOMPARE(manager->currentPageName(), QString("new.png"));
    QCOMPARE(center(), pageColor(9));
}

void ViewerTest::partialAndRepeatedWrites()
{
    const auto effect = qApp->profile().shader.effect;
    auto restore = qScopeGuard([&] { qApp->profile().shader.effect = effect; });
    qApp->profile().shader.effect = qvEnums::CpuMks2021;
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && dir.mkpath("."));
    const auto target = dir.filePath("one.png");
    QVERIFY(QFile::copy(page(0), target));
    QVERIFY(manager->loadVolume(dir.path()));
    QTRY_COMPARE(center(), pageColor(0));
    QTest::qWait(250); // Let the initial catch-up scan finish.
    QVERIFY(writeBytes(target, {}));
    QTest::qWait(350);
    QCOMPARE(center(), pageColor(0)); // Keep the last good frame during a save.
    for (int i = 1; i <= 3; ++i) {
        QSaveFile save(target);
        QVERIFY(save.open(QIODevice::WriteOnly));
        QVERIFY(QImage(page(i)).save(&save, "PNG"));
        // Rotate the empty file while the viewer retries the partial read.
        // MoveFileEx cannot overwrite an open destination on Windows.
        if (i == 1)
            QVERIFY(QFile::rename(target, dir.filePath("empty.bak")));
        QVERIFY2(save.commit(), qPrintable(save.errorString()));
        QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(i), 2500);
    }
    QFile changed(page(4));
    QVERIFY(changed.open(QIODevice::ReadOnly));
    QVERIFY(writeBytes(target, changed.readAll()));
    QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(4), 2500);

    // Permanently broken data must stop retrying and still recover on a later save.
    QVERIFY(writeBytes(target, {}));
    QTRY_VERIFY_WITH_TIMEOUT(manager->currentPageCount() == 1
                             && manager->currentPageContent().first().pixels.isNull(), 3500);
    QSignalSpy reloaded(manager, &PageManager::readyForPaint);
    QTest::qWait(350);
    QCOMPARE(reloaded.size(), 0);
    QVERIFY(changed.seek(0));
    QVERIFY(writeBytes(target, changed.readAll()));
    QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(4), 2500);
}

void ViewerTest::liveSizeOrder()
{
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    const auto order = qApp->profile().files.order;
    auto restore = qScopeGuard([&] { qApp->profile().files.order = order; });
    qApp->profile().files.order = qvEnums::SortByFileSize;
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && dir.mkpath("."));
    QFile source(page(1));
    QVERIFY(source.open(QIODevice::ReadOnly));
    const auto bytes = source.readAll();
    const auto other = dir.filePath("other.png");
    QVERIFY(writeBytes(other, bytes + QByteArray(100, ' ')));
    QVERIFY(writeBytes(dir.filePath("selected.png"), bytes + QByteArray(50, ' ')));
    QVERIFY(manager->loadVolume(dir.path()));
    QCOMPARE(manager->currentPageName(), QString("selected.png"));
    QCOMPARE(manager->currentPage(), 0);
    QTest::qWait(250);
    // An in-place save of a non-visible neighbor can change the order.
    QVERIFY(writeBytes(other, bytes));
    QTRY_COMPARE_WITH_TIMEOUT(manager->currentPage(), 1, 3500);
    QCOMPARE(manager->currentPageName(), QString("selected.png"));
}

void ViewerTest::bulkMoveAndSwitch()
{
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && dir.mkpath("."));
    QDir root(dir.path());
    QVERIFY(root.mkdir("out"));
    for (int i = 0; i < 80; ++i)
        QVERIFY(QFile::copy(page(i % 20), root.filePath(QString::number(i) + ".png")));
    QVERIFY(manager->loadVolume(dir.path()));
    QCOMPARE(manager->size(), 80);
    // Run past the watch window, return to its evicted first entry and
    // change the file in place. The visible page must still track writes.
    for (int i = 0; i < 36; ++i)
        QVERIFY(manager->nextPage());
    manager->firstPage();
    QTRY_COMPARE(center(), pageColor(0));
    QFile updated(page(10));
    QVERIFY(updated.open(QIODevice::ReadOnly));
    QVERIFY(writeBytes(root.filePath("0.png"), updated.readAll()));
    QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(10), 2500);
    manager->lastPage();
    for (int i = 5; i < 79; ++i) {
        const auto name = QString::number(i) + ".png";
        QVERIFY(root.rename(name, "out/" + name));
    }
    QVERIFY(manager->prevPage());
    QTRY_COMPARE_WITH_TIMEOUT(manager->size(), 6, 2500);
    QTRY_COMPARE(center(), pageColor(4));
    QVERIFY(root.remove("4.png"));
    QTRY_COMPARE(center(), pageColor(19));
    QCOMPARE(manager->currentPageName(), QString("79.png"));
    QVERIFY(manager->loadVolume(root.filePath("out")));
    QCOMPARE(manager->size(), 74);
    QVERIFY(root.remove("out/5.png"));
    QVERIFY(manager->loadVolume(dir.path()));
    QTest::qWait(300);
    QCOMPARE(manager->size(), 5);
    QCOMPARE(manager->currentPageName(), QString("79.png"));
    QTRY_COMPARE(center(), pageColor(19));
}

void ViewerTest::fillEmptyFolder()
{
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(liveFolders.isValid() && dir.mkpath("."));
    QVERIFY(!manager->loadVolume(dir.path()));
    QCOMPARE(manager->currentPageCount(), 0);

    // Use copies only. A supplied JPEG XL workload can exercise the
    // same transitions with full-size photos instead of test patterns.
    QStringList files{page(1), page(2)};
    const auto extra = qEnvironmentVariable("QV_WORKLOAD");
    if (!extra.isEmpty()) {
        const auto samples = QDir(extra).entryInfoList({"*.jxl"}, QDir::Files, QDir::Name);
        if (samples.size() >= 2)
            files = {samples[0].absoluteFilePath(), samples[1].absoluteFilePath()};
    }
    const auto target = dir.filePath("first." + QFileInfo(files.first()).suffix());
    qint64 oldKey = 0;
    for (const auto &name : files) {
        QFile source(name);
        QVERIFY(source.open(QIODevice::ReadOnly));
        QSaveFile save(target);
        QVERIFY(save.open(QIODevice::WriteOnly));
        QCOMPARE(save.write(source.readAll()), source.size());
        QVERIFY(save.commit());
        QTRY_VERIFY_WITH_TIMEOUT(manager->currentPageCount() == 1
                                 && !manager->currentPageContent().first().pixels.isNull()
                                 && manager->currentPageContent().first().pixels.cacheKey() != oldKey
                                 && manager->currentPageContent().first().fileBytes == size_t(source.size()), 8000);
        oldKey = manager->currentPageContent().first().pixels.cacheKey();
    }
    QVERIFY(QFile::remove(target));
    QTRY_COMPARE(manager->size(), 0);
    QVERIFY(view->scene()->items().isEmpty());
}

void ViewerTest::copyDisplayedFile()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(dir.mkpath("."));
    const auto local = dir.filePath("写真 50% #1.png");
    QVERIFY(QFile::copy(page(4), local));
    QVERIFY(pages->loadVolume(dir.path()));
    QTRY_COMPARE(center(), pageColor(4));
    auto *clipboard = qApp->clipboard();
    auto *menu = window->findChild<QMenu *>("menuContextMenu");
    QVERIFY(menu && menu->actions().contains(action("actionCopyAsPath")));
    view->setFocus();
    QTest::keyClick(view, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(clipboard->text(), '"' + QDir::toNativeSeparators(local) + '"');
    QVERIFY(!clipboard->mimeData()->hasUrls());
    action("actionCopyFile")->trigger();
    const auto *mime = clipboard->mimeData();
    QVERIFY(mime && mime->hasUrls());
    QCOMPARE(mime->urls(), QList<QUrl>{QUrl::fromLocalFile(local)});
    QCOMPARE(mime->text(), QDir::toNativeSeparators(local));

    const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.cbz");
    QVERIFY(pages->loadVolume(src + "::chapter 1/page2.bmp"));
    action("actionCopyAsPath")->trigger();
    QCOMPARE(clipboard->text(), '"' + pages->currentPagePath() + '"');
    QVERIFY(!clipboard->mimeData()->hasUrls());
    action("actionCopyFile")->trigger();
    QCOMPARE(clipboard->text(), pages->currentPagePath());
    QVERIFY(!clipboard->mimeData()->hasUrls());
    const auto last = clipboard->text();
    QVERIFY(!pages->loadVolume(dir.filePath("missing")));
    action("actionCopyAsPath")->trigger();
    QCOMPARE(clipboard->text(), last);
    action("actionCopyFile")->trigger();
    QCOMPARE(clipboard->text(), last);
}

void ViewerTest::fileDestinations()
{
    auto *pages = window->findChild<PageManager *>();
    auto *configure = action("actionConfigureDestinations");
    auto *copyMenu = window->findChild<QMenu *>("menuCopyTo");
    auto *moveMenu = window->findChild<QMenu *>("menuMoveTo");
    QVERIFY(pages && copyMenu && moveMenu);
    for (auto *id : {"menuFile", "menuContextMenu"}) {
        auto *menu = window->findChild<QMenu *>(id);
        QVERIFY(menu && menu->actions().contains(copyMenu->menuAction()) && menu->actions().contains(moveMenu->menuAction()));
    }
    QVERIFY(copyMenu->actions().contains(configure) && moveMenu->actions().contains(configure));

    const QDir root(liveFolders.filePath(QTest::currentTestFunction()));
    const QDir source(root.filePath("in"));
    const QDir target(root.filePath("選別 & ready"));
    QVERIFY(source.mkpath(".") && target.mkpath("."));
    const auto first = source.filePath("a.photo.png");
    const auto second = source.filePath("b.png");
    QVERIFY(QFile::copy(page(1), first));
    QVERIFY(QFile::copy(page(2), second));
    QVERIFY(QFile::copy(page(3), target.filePath("a.photo.png")));
    QVERIFY(pages->loadVolume(source.path()));
    QTRY_COMPARE(center(), pageColor(1));

    auto &folders = qApp->profile().files.destinations;
    const auto oldFolders = folders;
    auto &keys = window->shortcuts().keys;
    const auto oldCopy = keys.getKey("actionCopyToFolder3");
    const auto oldMove = keys.getKey("actionMoveToFolder3");
    const auto restore = qScopeGuard([&] {
        folders = oldFolders;
        keys.updateKey("actionCopyToFolder3", oldCopy);
        keys.updateKey("actionMoveToFolder3", oldMove);
        window->resetShortcutKeys();
    });
    const auto edit = [&](const QString &path, bool accept) {
        bool edited = false;
        QObject context;
        QTimer::singleShot(0, &context, [&] {
            auto *dialog = window->findChild<QDialog *>("destinationDialog");
            if (!dialog)
                return;
            auto *field = dialog->findChild<QLineEdit *>("destination3");
            auto *buttons = dialog->findChild<QDialogButtonBox *>();
            if (!field || !buttons) {
                dialog->reject();
                return;
            }
            field->setText(QDir::toNativeSeparators(path));
            edited = true;
            buttons->button(accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
        });
        configure->trigger();
        return edited;
    };
    QVERIFY(edit(target.path(), true));
    QVERIFY(edit(source.path(), false));
    QCOMPARE(folders, QStringList({"", "", target.path()}));
    QSettings settings(root.filePath("settings.ini"), QSettings::IniFormat);
    qApp->profile().write(settings);
    settings.sync();
    QSettings reloaded(settings.fileName(), QSettings::IniFormat);
    QCOMPARE(ViewerProfile::read(reloaded, 1920).files.destinations, folders);

    auto *copy = action("actionCopyToFolder3");
    auto *move = action("actionMoveToFolder3");
    QVERIFY(copy->isEnabled() && move->isEnabled() && !copy->autoRepeat() && !move->autoRepeat());
    QVERIFY(copy->text().contains("&&") && copy->iconText() != move->iconText());
    QVERIFY(!action("actionMoveToFolder1")->isVisible());
    QVERIFY(copy->shortcuts().isEmpty() && move->shortcuts().isEmpty());
    keys.updateKey(copy->objectName(), QKeySequence("Ctrl+Alt+8"));
    keys.updateKey(move->objectName(), QKeySequence("Ctrl+Alt+9"));
    window->resetShortcutKeys();
    {
        const auto initial = qApp->profile().ui.language;
        const auto restoreLanguage = qScopeGuard([&] { qApp->languageSelector()->resetTranslator(initial); });
        qApp->languageSelector()->resetTranslator("German");
        QCOMPARE(keys.nameByGroups().key(copy->objectName()), QString("Zielordner"));
        QCOMPARE(window->shortcuts().mouse.nameByGroups().key(move->objectName()), QString("Zielordner"));
        QCOMPARE(keys.nameByGroups().size(), keys.actions().size());
    }
    QCOMPARE(window->shortcuts().actionFor(QKeySequence("Ctrl+Alt+8")), copy);
    QCOMPARE(window->shortcuts().actionFor(QKeySequence("Ctrl+Alt+9")), move);

    QStringList warnings;
    QTimer errors;
    connect(&errors, &QTimer::timeout, &errors, [&] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            warnings.append(box->text());
            box->accept();
        }
    });
    errors.start(25);
    QTest::keyClick(view, Qt::Key_8, Qt::ControlModifier | Qt::AltModifier);
    QTRY_VERIFY(copy->isEnabled());
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(", ")));
    const auto bytes = FileLoaderDirectory::readFile(first);
    QVERIFY(!bytes.isEmpty());
    QCOMPARE(FileLoaderDirectory::readFile(target.filePath("a.photo (2).png")), bytes);
    QCOMPARE(FileLoaderDirectory::readFile(target.filePath("a.photo.png")), FileLoaderDirectory::readFile(page(3)));
    QCOMPARE(pages->currentPageName(), QString("a.photo.png"));
    QTest::keyClick(view, Qt::Key_9, Qt::ControlModifier | Qt::AltModifier);
    QTRY_VERIFY(move->isEnabled());
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(", ")));
    QTRY_COMPARE(pages->currentPageName(), QString("b.png"));
    QTRY_COMPARE(center(), pageColor(2));
    QVERIFY(!QFileInfo::exists(first) && QFileInfo::exists(second));
    QCOMPARE(FileLoaderDirectory::readFile(target.filePath("a.photo (3).png")), bytes);
    QCOMPARE(FileLoaderDirectory::readFile(target.filePath("a.photo (2).png")), bytes);
    QCOMPARE(FileLoaderDirectory::readFile(target.filePath("a.photo.png")), FileLoaderDirectory::readFile(page(3)));

    QVERIFY(edit(source.path(), true));
    move->trigger();
    QTRY_COMPARE(warnings.size(), 1);
    QVERIFY(QFileInfo::exists(second));

    // The operation owns the selected path. An intervening open must not
    // retarget the transfer or force the new folder back to its first image.
    const QDir other(root.filePath("elsewhere"));
    QVERIFY(other.mkpath("."));
    QVERIFY(QFile::copy(page(4), other.filePath("a.png")));
    QVERIFY(QFile::copy(page(5), other.filePath("b.png")));
    QVERIFY(edit(target.path(), true));
    QKeyEvent held(QEvent::KeyPress, Qt::Key_9, Qt::ControlModifier | Qt::AltModifier, {}, true);
    QCoreApplication::sendEvent(view, &held);
    QVERIFY(move->isEnabled() && QFileInfo::exists(second));
    move->trigger();
    QVERIFY(!move->isEnabled());
    QVERIFY(pages->loadVolume(other.filePath("b.png")));
    QTRY_VERIFY(move->isEnabled());
    QCOMPARE(warnings.size(), 1);
    QTRY_COMPARE(center(), pageColor(5));
    QVERIFY(QFileInfo::exists(other.filePath("b.png")) && !QFileInfo::exists(second));
    QCOMPARE(FileLoaderDirectory::readFile(target.filePath("b.png")), FileLoaderDirectory::readFile(page(2)));
    QVERIFY(pages->loadVolume(qEnvironmentVariable("QV_TEST_ZIP")));
    QVERIFY(!move->isEnabled() && !copy->isEnabled());
    QVERIFY(edit({}, true));
    QVERIFY(folders.isEmpty() && !move->isVisible() && !copy->isVisible());
}

void ViewerTest::unavailableDestination()
{
    using namespace FileOperator;
    const QDir root(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(root.mkpath("out"));
    const auto path = root.filePath("original.png");
    QVERIFY(QFile::copy(page(1), path));
    Transfer request{Mode::Move, path, root.filePath("missing"), FileLoaderDirectory::version(QFileInfo(path))};
    QCOMPARE(transfer(request).failure, Failure::InvalidFolder);
    request.folder = root.path();
    QCOMPARE(transfer(request).failure, Failure::SameFolder);
    // Replacing the source while the job is queued must leave the new file untouched.
    request.folder = root.filePath("out");
    QVERIFY(writeBytes(path, "replacement"));
    QCOMPARE(transfer(request).failure, Failure::Changed);
    QCOMPARE(FileLoaderDirectory::readFile(path), QByteArray("replacement"));
    QVERIFY(!QFileInfo::exists(root.filePath("out/original.png")));
}

void ViewerTest::lockedAndRenamedPage()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(dir.mkpath("."));
    const auto src = dir.filePath("one.png");
    const auto other = dir.filePath("two.png");
    QVERIFY(QFile::copy(page(1), src));
    QVERIFY(QFile::copy(page(2), other));
    QVERIFY(pages->loadVolume(dir.path()));
    QTRY_COMPARE(center(), pageColor(1));
    {
        const auto native = QDir::toNativeSeparators(src).toStdWString();
        HANDLE held = CreateFileW(native.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        QVERIFY(held != INVALID_HANDLE_VALUE);
        const auto release = qScopeGuard([&] { CloseHandle(held); });
        const auto confirm = qApp->profile().files.confirmDelete;
        const auto restore = qScopeGuard([&] { qApp->profile().files.confirmDelete = confirm; });
        qApp->profile().files.confirmDelete = false;
        QObject context;
        bool warned = false;
        QTimer::singleShot(0, &context, [&] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                warned = box->text().contains("one.png");
                box->accept();
            }
        });
        action("actionDeletePage")->trigger();
        QVERIFY(QFileInfo::exists(src));
        QCOMPARE(pages->currentPageName(), QString("one.png"));
        QVERIFY(warned);
    }
    RenameDialog dialog(window, dir.path(), "one.png");
    auto *box = dialog.findChild<QDialogButtonBox *>("buttonBox");
    QVERIFY(box);
    auto *accept = box->button(QDialogButtonBox::Ok);
    QVERIFY(accept);
    auto *name = dialog.findChild<QLineEdit *>("editFilename");
    QVERIFY(name);
    name->setText("two.png");
    accept->click();
    QVERIFY(dialog.result() != QDialog::Accepted);
    QVERIFY(QFileInfo::exists(src) && QFileInfo::exists(other));
    name->setText("新 50%.png");
    accept->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QVERIFY(!QFileInfo::exists(src));
    QVERIFY(pages->loadVolume(dir.filePath(dialog.newName())));
    QTRY_COMPARE(pages->currentPageName(), dialog.newName());
    QTRY_COMPARE(center(), pageColor(1));
}

void ViewerTest::deleteLastPage()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(dir.mkpath("."));
    const auto first = dir.filePath("first.png");
    const auto last = dir.filePath("last.png");
    QVERIFY(QFile::copy(page(1), first));
    QVERIFY(QFile::copy(page(2), last));
    QVERIFY(pages->loadVolume(dir.path()));
    pages->lastPage();
    QTRY_COMPARE(center(), pageColor(2));
    const auto confirm = qApp->profile().files.confirmDelete;
    const auto restore = qScopeGuard([&] { qApp->profile().files.confirmDelete = confirm; });
    qApp->profile().files.confirmDelete = true;
    view->setFocus();
    // Exercise the real Delete prompt without touching the user's recycle bin.
    auto answer = [this](QMessageBox::StandardButton response) {
        QTimer::singleShot(0, window, [response] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                box->button(response)->click();
        });
    };
    QSignalSpy asked(action("actionRecyclePage"), &QAction::triggered);
    answer(QMessageBox::Cancel);
    QTest::keyClick(view, Qt::Key_Delete);
    QCOMPARE(asked.count(), 1);
    QVERIFY(QFileInfo::exists(last));
    for (const auto &name : {last, first}) {
        QCOMPARE(QDir::fromNativeSeparators(pages->currentPagePath()), name);
        answer(QMessageBox::Ok);
        QTest::keyClick(view, Qt::Key_Delete, Qt::ShiftModifier);
        QVERIFY(!QFileInfo::exists(name));
        QTRY_COMPARE(pages->size(), name == last ? 1 : 0);
        if (name == last)
            QTRY_COMPARE(center(), pageColor(1));
    }
    QCOMPARE(pages->currentPageCount(), 0);
    QVERIFY(view->scene()->items().isEmpty());
}

void ViewerTest::folderPaneChanges()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(dir.mkpath("."));
    for (int i = 1; i <= 3; ++i)
        QVERIFY(QFile::copy(page(i), dir.filePath(QString::number(i) + ".png")));
    QVERIFY(pages->loadVolume(dir.path()));
    window->createFolderWindow(true, dir.path());
    const auto close = qScopeGuard([&] { window->closeAllDockedWindow(); });
    auto *folder = window->findChild<FolderWindow *>();
    QVERIFY(folder);
    auto *tree = folder->findChild<QTreeView *>("folderView");
    QVERIFY(tree);
    auto *model = tree->model();
    QCOMPARE(model->rowCount(), 3);
    tree->setCurrentIndex(model->index(2, 0));
    QTRY_COMPARE(center(), pageColor(3));
    QVERIFY(QFile::remove(dir.filePath("1.png")));
    QTRY_COMPARE(pages->size(), 2);
    QTRY_COMPARE(center(), pageColor(3));
    QTRY_COMPARE(model->rowCount(), 2);
    QCOMPARE(tree->currentIndex().data().toString(), QString("3.png"));
    QVERIFY(QFile::copy(page(4), dir.filePath("4.png")));
    QTRY_COMPARE(model->rowCount(), 3);
    QTRY_COMPARE(pages->size(), 3);
    QCOMPARE(model->index(2, 0).data().toString(), QString("4.png"));
    auto *byDate = folder->findChild<QAction *>("actionOrderByUpdatedAt");
    QVERIFY(byDate);
    const auto restoreOrder = qScopeGuard([&] { qApp->profile().folder.order = qvEnums::OrderByName; });
    byDate->trigger();
    QCOMPARE(qApp->profile().folder.order, qvEnums::OrderByUpdatedAt);
    QCOMPARE(model->rowCount(), 3);
    QVERIFY(!model->index(-1, 0).isValid());
    QVERIFY(!model->index(3, 0).isValid());
    QVERIFY(!model->index(0, 0, model->index(0, 0)).isValid());
    QSignalSpy opens(folder, &FolderWindow::openVolume);
    tree->setCurrentIndex({});
    folder->on_currentItem_triggered();
    QCOMPARE(opens.size(), 0);

    const bool random = qApp->profile().slideshow.random;
    qApp->profile().slideshow.random = true;
    pages->onSlideShowStarted();
    const auto stop = qScopeGuard([&] {
        pages->onSlideShowStopped();
        qApp->profile().slideshow.random = random;
    });
    const auto removed = pages->currentPageName();
    QVERIFY(QFile::remove(dir.filePath(removed)));
    QTRY_COMPARE(pages->size(), 2);
    QTRY_COMPARE(model->rowCount(), 2);
    pages->firstPage();
    QVERIFY(pages->currentPageName() != removed);
    QVERIFY(pages->nextPage());
    QVERIFY(pages->currentPageName() != removed);
}

void ViewerTest::archiveNavigation_data()
{
    QTest::addColumn<QString>("archive");
    QTest::newRow("zip") << "pages.cbz";
    QTest::newRow("solid") << "pages.7z";
}

void ViewerTest::archiveNavigation()
{
    QFETCH(QString, archive);
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath(archive);
    // Twelve nested, numbered 24-bit BMPs, increasing in size and decreasing
    // in date. Pages use the same solid colors as the folder fixtures.
    const auto path = liveFolders.filePath("本 " + archive);
    QVERIFY(QFile::copy(src, path));
    const auto firstAlone = qApp->profile().view.coverAlone;
    const auto restore = qScopeGuard([&] {
        qApp->profile().view.coverAlone = firstAlone;
        if (qApp->profile().view.dual)
            action("actionDualView")->trigger();
        if (window->isFullScreen())
            action("actionFullscreen")->trigger();
    });
    qApp->profile().view.coverAlone = false;
    QVERIFY(manager->loadVolume(path));
    QCOMPARE(manager->size(), 12);
    manager->sort(qvEnums::SortByFileName);
    QTRY_COMPARE(center(), pageColor(1));
    action("actionFullscreen")->trigger();
    QTRY_VERIFY(window->isFullScreen());
    view->setFocus();
    QTest::keyClick(view, Qt::Key_Y);
    for (int first = 1; first <= 9; first += 2) {
        if (first > 1)
            QTest::keyClick(view, Qt::Key_Space);
        QTRY_COMPARE(manager->currentPageCount(), 2);
        const auto &spread = manager->currentPageContent();
        QCOMPARE(spread.first().pixels.pixelColor(0, 0), pageColor(first));
        QCOMPARE(spread.last().pixels.pixelColor(0, 0), pageColor(first + 1));
    }
    QTest::keyClick(view, Qt::Key_Y);
    QTRY_COMPARE(manager->currentPageCount(), 1);
    QTRY_COMPARE(center(), pageColor(9));
    if (archive.endsWith(".cbz") && qEnvironmentVariableIsSet("QV_TEST_IDLE_ARCHIVE"))
        QTest::qWait(6000);
    for (int i = 8; i > 0; --i) {
        action("actionPrevPage")->trigger();
        QTRY_COMPARE(center(), pageColor(i));
    }
    manager->sort(qvEnums::SortByFileNameDescending);
    QTRY_COMPARE(center(), pageColor(12));
    manager->sort(qvEnums::SortByFileSize);
    QTRY_COMPARE(center(), pageColor(1));
    manager->sort(qvEnums::SortByModifiedTime);
    QTRY_COMPARE(center(), pageColor(12));
    QVERIFY(manager->loadVolume(path + "::chapter 1/page5.bmp"));
    QCOMPARE(manager->currentPageName(), QString("chapter 1/page5.bmp"));
    QTRY_COMPARE(center(), pageColor(5));
}

void ViewerTest::rarAndCompressedBooks()
{
    const QDir fixtures(qEnvironmentVariable("QV_TEST_ARCHIVES"));
    if (!fixtures.exists("書籍.cbr"))
        QSKIP("Set QV_TEST_ARCHIVES for the archive corpus");
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(dir.mkpath("."));
    auto *catalogs = window->findChild<ThumbnailManager *>();
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(catalogs && pages);
    const QImage original(fixtures.filePath("test.jpg"));
    QVERIFY(!original.isNull());
    const auto middle = original.rect().center();
    const QStringList books{"書籍.cbr", "Rar.solid.rar", "Rar5.solid.rar", "image.tar.gz",
                            "image.tar.bz2", "image.tar.xz", "image.cab"};
    for (const auto &name : books) {
        const auto path = dir.filePath(name);
        QVERIFY(QFile::copy(fixtures.filePath(name), path));
        QVERIFY2(pages->loadVolume(path), qPrintable(name));
        QCOMPARE(pages->size(), 1);
        QTRY_VERIFY(!pages->currentPageContent().isEmpty());
        QTRY_COMPARE(pages->currentPageContent().first().pixels.size(), original.size());
        QCOMPARE(pages->currentPageContent().first().pixels.pixelColor(middle), original.pixelColor(middle));
    }
    CatalogRecord request{};
    request.name = "Book covers";
    request.path = dir.path();
    auto *job = indexCatalog(catalogs, request);
    QVERIFY(job);
    QVERIFY(job->future().resultCount() == 1 && job->result().created);
    QStringList covers;
    for (const auto &volume : catalogs->volumes()) {
        const auto path = QDir::fromNativeSeparators(volume.path);
        if (QFileInfo(path).absolutePath() == dir.absolutePath() && !QImage::fromData(volume.thumbnail).isNull())
            covers.append(QFileInfo(path).fileName());
    }
    for (const auto &name : books)
        QVERIFY2(covers.contains(name), qPrintable(name));
}

void ViewerTest::archiveCatalog()
{
    auto *catalogs = window->findChild<ThumbnailManager *>();
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(catalogs && pages);
    const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.7z");
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(dir.mkpath("."));
    const auto book = dir.filePath("book.7z");
    QVERIFY(QFile::copy(src, book));
    QVERIFY(writeBytes(dir.filePath("broken.7z"), "not an archive"));
    CatalogRecord request{};
    request.name = "Archives";
    request.path = dir.path();
    auto *job = indexCatalog(catalogs, request);
    QVERIFY(job);
    const auto result = job->future().results();
    QCOMPARE(result.size(), 1);
    QVERIFY(result.first().created);
    bool hasCover = false;
    for (const auto &volume : catalogs->volumes()) {
        if (QDir::fromNativeSeparators(volume.path) == book)
            hasCover = !QImage::fromData(volume.thumbnail).isNull();
    }
    QVERIFY(hasCover);

    window->createFolderWindow(true, dir.path());
    const auto close = qScopeGuard([&] { window->closeAllDockedWindow(); });
    auto *folder = window->findChild<FolderWindow *>();
    QVERIFY(folder);
    auto *tree = folder->findChild<QTreeView *>("folderView");
    QVERIFY(tree);
    auto *model = tree->model();
    QCOMPARE(model->rowCount(), 2);
    for (int row = 0; row < 2; ++row) {
        const auto idx = model->index(row, 0);
        if (idx.data().toString().contains("book.7z")) {
            folder->on_itemSingleClicked(idx);
            QTRY_COMPARE(pages->size(), 12);
            QTRY_COMPARE(center(), pageColor(1));
            return;
        }
    }
    QFAIL("Archive missing from the folder pane");
}
