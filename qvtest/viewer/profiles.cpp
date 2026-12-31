#include "tst_viewer.h"
#include "brightnesswindow.h"
#include "catalog/catalogwindow.h"
#include "fileassocdialog.h"
#include "folderwindow.h"
#include "shortcuts/keyconfigdialog.h"
#include "shortcuts/mouseconfigdialog.h"
#include "optionsdialog.h"
#include <QProcess>

using namespace ViewerFixtures;

void ViewerTest::fileAssociations()
{
    // Read only from this test directory. Never apply changes or invoke
    // the administrator helper or Windows' default-apps panel.
    const auto previous = FileAssocDialog::RegFormat;
    FileAssocDialog::RegFormat = QSettings::IniFormat;
    auto restore = qScopeGuard([&] { FileAssocDialog::RegFormat = previous; });
    FileAssocDialog dialog;
    auto *all = dialog.findChild<QPushButton *>("btnAllOn");
    auto *none = dialog.findChild<QPushButton *>("btnAllOff");
    QVERIFY(all && none);
    all->click();
    const auto selected = dialog.enumrateFormats();
    QVERIFY(selected.contains("Jpeg") && selected.contains("Png"));
    const auto plugins = QDir(qEnvironmentVariable("QV_TEST_BIN") + "/imageformats");
    for (const QString &format : {QString("Jxl"), QString("Avif"), QString("Heic"), QString("Heif")}) {
        const bool available = plugins.exists(format == "Jxl" ? "qjxl.dll" : "qheif.dll");
        auto *box = dialog.findChild<QCheckBox *>("checkBox" + format);
        QVERIFY(box);
        QCOMPARE(box->isHidden(), !available);
        QCOMPARE(selected.contains(format), available);
    }
    none->click();
    QVERIFY(dialog.enumrateFormats().isEmpty());
    const auto app = QDir::toNativeSeparators(root() + "/QuickViewer.exe");
    QCOMPARE(dialog.getExecuteApplication(), "\"" + app + "\" \"%1\"");
    const auto icon = QDir::toNativeSeparators(root() + "/iconengines/qv_jpeg.ico");
    QCOMPARE(dialog.getIconPath("qv_jpeg.ico"), "\"" + icon + "\"");
}

void ViewerTest::chineseZoomLabel()
{
    auto *selector = qApp->languageSelector();
    const auto original = qApp->profile().ui.language;
    const auto restore = qScopeGuard([&] { selector->resetTranslator(original); });
    selector->resetTranslator("Chinese");
    QCOMPARE(action("actionShowRetouchWindow")->text(), QString("调整亮度、对比度或伽马值"));
    QCOMPARE(action("actionScrollWithCursorWhenZooming")->text(), QString("缩放时跟随鼠标指针滚动"));
}

void ViewerTest::missingTextCatalog()
{
    auto *selector = qApp->languageSelector();
    const auto initial = qApp->profile().ui.language;
    const auto force = selector->ForceUseText();
    const auto restore = qScopeGuard([&] {
        selector->setForceUseText(force);
        selector->resetTranslator(initial);
    });
    selector->setForceUseText(true);
    selector->resetTranslator("Spanish");
    auto *files = window->findChild<QMenu *>("menuFile");
    QVERIFY(files);
    QCOMPARE(files->title(), QString("&Archivo"));
}

void ViewerTest::missingTheme()
{
    const auto theme = qApp->profile().ui.theme;
    const auto restore = qScopeGuard([&] { qApp->setUiTheme(theme); });
    qApp->setUiTheme("Dark");
    QVERIFY(!qApp->styleSheet().isEmpty());
    qApp->setUiTheme("UnknownTheme");
    QCOMPARE(qApp->profile().ui.theme, QString("Default"));
    QFile fallback(":/themes/Default.qss");
    QVERIFY(fallback.open(QIODevice::ReadOnly));
    QCOMPARE(qApp->styleSheet(), QString::fromUtf8(fallback.readAll()));
}

void ViewerTest::versionHelp()
{
    QDesktopServices::setUrlHandler("https", this, "captureVersionUrl");
    const auto restore = qScopeGuard([] { QDesktopServices::unsetUrlHandler("https"); });
    action("actionCheckVersion")->trigger();
    QCOMPARE(property("versionUrl").toUrl(),
             QUrl("https://raw.githubusercontent.com/juhaase/quickviewer/master/CHANGELOG.md"));
}

static QAction *languageChoice(QMenu *menu, const QString &name)
{
    for (auto *item : menu->actions())
        if (item->text() == name)
            return item;
    return nullptr;
}

void ViewerTest::languageMenu()
{
    auto *languages = window->findChild<QMenu *>("menuChange_Language");
    auto *files = window->findChild<QMenu *>("menuFile");
    auto *next = action("actionNextPage");
    QVERIFY(languages && files && next);
    const auto shortcuts = next->shortcuts();
    const auto original = qApp->profile().ui.language;
    auto *initial = languageChoice(languages, original);
    auto *english = languageChoice(languages, "English");
    auto *spanish = languageChoice(languages, "Spanish");
    QVERIFY2(initial && english && spanish, qPrintable(qApp->getTranslationPath()));
    auto restore = qScopeGuard([&] { initial->trigger(); });
    english->trigger();
    QCOMPARE(qApp->profile().ui.language, QString("English"));
    const auto originalTitle = files->title();
    QVERIFY(!originalTitle.isEmpty());
    spanish->trigger();
    QCOMPARE(qApp->profile().ui.language, QString("Spanish"));
    QVERIFY(spanish->isChecked() && !english->isChecked());
    QCOMPARE(files->title(), QString("&Archivo"));
    QDialogButtonBox buttons(QDialogButtonBox::Cancel);
    QCOMPARE(buttons.button(QDialogButtonBox::Cancel)->text().remove('&'), QString("Cancelar"));
    QVERIFY(files->title() != originalTitle);
    QCOMPARE(next->shortcuts(), shortcuts);
    english->trigger();
    QCOMPARE(files->title(), originalTitle);
    QCOMPARE(next->text(), QString("&Next page"));
    QDialogButtonBox restored(QDialogButtonBox::Cancel);
    QCOMPARE(restored.button(QDialogButtonBox::Cancel)->text().remove('&'), QString("Cancel"));
    QVERIFY(english->isChecked() && !spanish->isChecked());
    QCOMPARE(next->shortcuts(), shortcuts);
}

void ViewerTest::installedLanguages_data()
{
    QTest::addColumn<QString>("caption");
    QTest::addColumn<QString>("catalog");
    for (const auto &info : std::as_const(qApp->languageSelector()->Languages())) {
        if (!info.OpenTextEditor)
            QTest::newRow(qPrintable(info.Caption)) << info.Caption
                << (info.Qm.isEmpty() ? QString("quickviewer_en.qm") : info.Qm);
    }
}

void ViewerTest::installedLanguages()
{
    QFETCH(QString, caption);
    QFETCH(QString, catalog);
    auto *menu = window->findChild<QMenu *>("menuChange_Language");
    auto *files = window->findChild<QMenu *>("menuFile");
    auto *compare = action("actionCompareFolders");
    QVERIFY(menu && files && compare);
    auto *initial = languageChoice(menu, qApp->profile().ui.language);
    auto *item = languageChoice(menu, caption);
    QVERIFY(initial && item);
    const auto restore = qScopeGuard([&] { initial->trigger(); });
    QTranslator expected;
    QVERIFY2(expected.load(catalog, qApp->getTranslationPath()), qPrintable(catalog));
    item->trigger();
    QVERIFY(item->isChecked());
    QCOMPARE(qApp->profile().ui.language, caption);
    QCOMPARE(files->title(), expected.translate("MainWindow", "&File"));
    KeyConfigDialog editor(window->shortcuts().keys, window, [](auto &) { return false; });
    for (const auto &[id, source] : {std::pair{"saveButton", "Save"}, {"clearButton", "Clear"}}) {
        const auto *button = editor.findChild<QPushButton *>(id);
        const auto text = expected.translate("ShortcutDialog", source);
        QVERIFY(button && !text.isEmpty());
        QCOMPARE(button->text(), text);
    }
    if (caption == "Portuguese (Brazil)")
        QCOMPARE(files->title().remove('&'), QString("Arquivo"));
    if (caption == "Portuguese (Portugal)")
        QCOMPARE(files->title().remove('&'), QString("Ficheiro"));
    QCOMPARE(compare->text(), expected.translate("MainWindow", "Compare folders…"));
    QVERIFY(!compare->text().isEmpty());
    const auto &groups = window->shortcuts().keys.nameByGroups();
    QCOMPARE(groups.key("actionShaderCpuArea"), expected.translate("QVApplication", "Scaling", "Scaling Action Group"));
    QCOMPARE(groups, window->shortcuts().mouse.nameByGroups());
    if (caption != "English") {
        QVERIFY(compare->text() != "Compare folders…");
        QDialogButtonBox buttons(QDialogButtonBox::Cancel);
        QVERIFY(buttons.button(QDialogButtonBox::Cancel)->text().remove('&') != "Cancel");
    }
}

void ViewerTest::translatedTheme()
{
    auto *selector = qApp->languageSelector();
    const auto original = qApp->profile();
    const auto restore = qScopeGuard([&] {
        qApp->profile() = original;
        qApp->setUiTheme(original.ui.theme);
        selector->resetTranslator(original.ui.language);
    });
    selector->resetTranslator("German");
    qApp->setUiTheme("Dark");
    OptionsDialog options(window);
    auto *themes = options.findChild<QComboBox *>("comboBoxThemeSelector");
    QVERIFY(themes);
    QCOMPARE(themes->currentText(), QString("Dunkel"));
    options.reflectResults();
    QCOMPARE(qApp->profile().ui.theme, QString("Dark"));
    themes->setCurrentIndex(0);
    options.reflectResults();
    QCOMPARE(qApp->profile().ui.theme, QString("Default"));
}

void ViewerTest::translatedPanels()
{
    auto *selector = qApp->languageSelector();
    const auto original = qApp->profile().ui.language;
    const auto restore = qScopeGuard([&] {
        window->closeAllDockedWindow();
        selector->resetTranslator(original);
    });
    selector->resetTranslator("English");
    QTemporaryDir empty;
    QVERIFY(empty.isValid());
    FolderWindow folder(nullptr);
    folder.setFolderPath(empty.path(), false);
    auto *tree = folder.findChild<QTreeView *>("folderView");
    auto *path = folder.findChild<QLabel *>("pathLabel");
    QVERIFY(tree && path);
    const auto folderPath = path->text();
    QVERIFY(!folderPath.isEmpty());
    BrightnessWindow brightness(nullptr);
    window->createCatalogWindow(true);
    auto *catalog = window->findChild<CatalogWindow *>();
    QVERIFY(catalog);
    auto *search = catalog->findChild<QComboBox *>("searchCombo");
    QVERIFY(search && search->lineEdit());
    const auto hint = search->lineEdit()->placeholderText();
    selector->resetTranslator("German");
    QTRY_COMPARE(folder.windowTitle(), QString("Ordnerliste"));
    QCOMPARE(path->text(), folderPath);
    QCOMPARE(tree->model()->index(0, 0).data().toString(), QString("Keine Ordner oder Archive gefunden"));
    QCOMPARE(brightness.windowTitle(), QString("Helligkeit anpassen"));
    QVERIFY(!search->lineEdit()->placeholderText().isEmpty());
    QVERIFY(search->lineEdit()->placeholderText() != hint);
    selector->resetTranslator("English");
    QTRY_COMPARE(search->lineEdit()->placeholderText(), hint);
    QCOMPARE(path->text(), folderPath);
}

void ViewerTest::readingProgress()
{
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    QString announced;
    bool paintedBeforeVolume = false;
    QObject observer;
    connect(manager, &PageManager::volumeChanged, &observer,
            [&](const QString &path) { announced = path; });
    connect(manager, &PageManager::readyForPaint, &observer, [&] {
        if (announced.isEmpty() || announced != manager->volumePath())
            paintedBeforeVolume = true;
    });
    QElapsedTimer clock;
    clock.start();
    const int before = paints;
    window->loadVolume(page(4));
    QVERIFY(waitForPage(4, before, clock) >= 0);
    QVERIFY(!paintedBeforeVolume);
    action("actionNextPage")->trigger();
    QTRY_COMPARE(center(), pageColor(5));
    qApp->bookshelfManager()->save();
    const auto loaded = BookProgressManager::load(root() + "/progress.ini");
    const auto key = QFileInfo(page(5)).absolutePath();
    QVERIFY(loaded.contains(key));
    QCOMPARE(loaded.value(key).Current, 5);
    QCOMPARE(loaded.value(key).Pages, 20);

    if (qEnvironmentVariableIntValue("QV_TEST_HANDOFF") == 1)
        verifyFileHandoff();
}

void ViewerTest::idleSingleInstance()
{
    // Waiting for another launch must not reserve an image worker.
    QVERIFY(QThreadPool::globalInstance()->waitForDone(3000));
}

void ViewerTest::isolatedProgress()
{
    const auto path = root() + "/alternate.ini";
    const auto key = root() + "/alternate";
    BookProgressManager progress(nullptr, path);
    progress.insert(key, {"Alternate", key, "01.png", 4, 1, false});
    progress.save();
    BookProgressManager reopened(nullptr, path);
    QVERIFY(reopened.contains(key));
    QCOMPARE(reopened.at(key).Current, 1);
    QVERIFY(!qApp->bookshelfManager()->contains(key));
}

void ViewerTest::progressAtStartup()
{
    const auto key = QFileInfo(page(5)).absolutePath();
    auto *books = qApp->bookshelfManager();
    BookProgress saved{"Pages", key, "05.png", 20, 5, false};
    books->insert(key, saved);
    books->save();

    // The first window can open a volume before the event loop starts.
    BookProgressManager reopened(qApp, root() + "/progress.ini");
    QVERIFY(reopened.contains(key));
    QCOMPARE(reopened.at(key).Current, 5);
    saved.Current = 6;
    reopened.insert(key, saved);
    QCoreApplication::processEvents();
    QCOMPARE(reopened.at(key).Current, 6);
}

void ViewerTest::incompleteProgress()
{
    QSettings settings(qApp->getFilePathOfApplicationSetting(PROGRESS_INI), QSettings::IniFormat);
    const auto restore = qScopeGuard([&] {
        settings.remove("Blank");
        settings.remove("Empty");
        settings.remove("Valid");
        settings.sync();
    });
    settings.setValue("Blank/Title", "No path");
    settings.setValue("Empty/Path", "empty");
    settings.setValue("Empty/Pages", 0);
    settings.setValue("Valid/Path", "later");
    settings.setValue("Valid/Pages", 5);
    settings.setValue("Valid/Current", 1);
    settings.sync();
    const auto loaded = BookProgressManager::load(root() + "/progress.ini");
    QVERIFY(loaded.contains("later"));
    QVERIFY(!loaded.contains("empty"));
    QCOMPARE(loaded.value("later").Current, 1);
}

void ViewerTest::resumeByName()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(dir.mkpath("."));
    for (int i = 1; i <= 5; ++i)
        QVERIFY(QFile::copy(page(i), dir.filePath(QString::number(i) + ".png")));
    // The user had reached 3.png before a new page sorted ahead of it.
    BookProgress saved{"Book", dir.path(), "3.png", 4, 1, false};
    qApp->bookshelfManager()->insert(dir.path(), saved);
    QVERIFY(pages->loadVolume(dir.path()));
    QCOMPARE(pages->currentPageName(), QString("3.png"));
    QTRY_COMPARE(center(), pageColor(3));
    QVERIFY(pages->loadVolume(dir.path() + "::2.png"));
    QTRY_COMPARE(center(), pageColor(2));
}

void ViewerTest::saveAfterIncompleteProgress()
{
    QSettings settings(qApp->getFilePathOfApplicationSetting(PROGRESS_INI), QSettings::IniFormat);
    const auto key = QFileInfo(page(0)).absolutePath();
    settings.setValue("Volume_9999/Path", key);
    settings.setValue("Volume_9999/Pages", 20);
    settings.setValue("Volume_9999/Current", 1);
    settings.sync();
    const auto restore = qScopeGuard([&] { settings.remove("Volume_9999"); });
    BookProgressManager reopened(qApp, root() + "/progress.ini");
    auto book = reopened.at(key);
    QCOMPARE(book.Current, 1);
    book.Current = 3;
    reopened.insert(key, book);
    reopened.save();
    QCOMPARE(BookProgressManager::load(root() + "/progress.ini").value(key).Current, 3);
}

void ViewerTest::exclusiveMenuChoices()
{
    auto check = [&](const char *first, const char *second, auto selected, auto read) {
        action(first)->trigger();
        action(second)->trigger();
        action(second)->trigger();
        QVERIFY(!action(first)->isChecked());
        QVERIFY(action(second)->isChecked());
        QCOMPARE(read(), selected);
    };
    check("actionCatalogViewIconNoText", "actionCatalogViewList", qvEnums::List,
          [] { return qApp->profile().catalog.viewMode; });
    action("actionCatalogViewIcon")->trigger();
    check("actionShaderNearestNeighbor", "actionShaderCpuSpline36", qvEnums::CpuSpline36,
          [] { return qApp->profile().shader.effect; });
    action("actionShaderBilinear")->trigger();
    check("actionSortByFileSizeDescending", "actionSortByFileName", qvEnums::SortByFileName,
          [] { return qApp->profile().files.order; });
}

void ViewerTest::zoomShortcutProfiles()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings settings(directory.filePath("viewer.ini"), QSettings::IniFormat);
    ViewerShortcuts fresh(settings.fileName());
    QCOMPARE(fresh.keys.getKey("actionZoom100"), QKeySequence("1"));
    QCOMPARE(fresh.keys.getKey("actionFitToRealSize"), QKeySequence("8"));
    QCOMPARE(fresh.keys.getKey("actionFitToWidth"), QKeySequence("9"));
    QCOMPARE(fresh.keys.getKey("actionFitToWindow"), QKeySequence("0"));
    QCOMPARE(fresh.keys.getKey("actionFastBackward"), QKeySequence("Shift+H, Num+1"));
    QCOMPARE(fresh.keys.getKey("actionFastForward"), QKeySequence("Shift+L, Num+3"));

    // Older builds stored empty placeholders for all the unbound fit actions.
    settings.setValue("KeyConfig/actionFitToWindow", "");
    settings.setValue("KeyConfig/actionFitToRealSize", "");
    settings.setValue("KeyConfig/actionFitToWidth", "Ctrl+9");
    settings.setValue("KeyConfig/actionRotate", "R, 1, 8");
    settings.sync();
    ViewerShortcuts upgraded(settings.fileName());
    QCOMPARE(upgraded.keys.getKey("actionFitToWindow"), QKeySequence("0"));
    QCOMPARE(upgraded.keys.getKey("actionFitToWidth"), QKeySequence("Ctrl+9"));
    QCOMPARE(upgraded.keys.getKey("actionRotate"), QKeySequence("R, 1, 8"));
    QVERIFY(upgraded.keys.getKey("actionZoom100").isEmpty());
    QVERIFY(upgraded.keys.getKey("actionFitToRealSize").isEmpty());
    upgraded.keys.updateKey("actionZoom200", {}, true);
    upgraded.keys.updateKey("actionFitToWindow", {}, true);
    upgraded.save();
    ViewerShortcuts reopened(settings.fileName());
    QVERIFY(reopened.keys.getKey("actionZoom200").isEmpty());
    QVERIFY(reopened.keys.getKey("actionFitToWindow").isEmpty());
    reopened.keys.resetByDefault();
    QCOMPARE(reopened.keys.getKey("actionZoom100"), QKeySequence("1"));
    QCOMPARE(reopened.keys.getKey("actionZoom200"), QKeySequence("2"));
    QCOMPARE(reopened.keys.getKey("actionFitToRealSize"), QKeySequence("8"));
}

void ViewerTest::shortcutEditor()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    ViewerShortcuts bindings(dir.filePath("test.ini"));
    // Two translated labels may match. Select by ID, never by the caption.
    QAction first("Zoom"), second("Zoom");
    auto *one = &first;
    auto *two = &second;
    bindings.keys.registAction("actionZoom100", one, "Image");
    bindings.keys.registAction("actionActualPixels", two, "Image");
    KeyConfigDialog editor(bindings.keys, window, [](auto &) { return false; });
    auto *tree = editor.findChild<QTreeWidget *>();
    auto *edit = editor.findChild<QLineEdit *>("shortcutEdit");
    auto *save = editor.findChild<QPushButton *>("saveButton");
    auto *clear = editor.findChild<QPushButton *>("clearButton");
    auto *message = editor.findChild<QLabel *>("warningLabel");
    auto *box = editor.findChild<QDialogButtonBox *>();
    QVERIFY(tree && edit && save && clear && message && box);
    editor.show();
    QCOMPARE(tree->topLevelItemCount(), 2);
    auto *row = tree->topLevelItem(0);
    if (row->data(0, Qt::UserRole).toString() != "actionActualPixels")
        row = tree->topLevelItem(1);
    tree->setCurrentItem(row);
    QVERIFY(edit->text().isEmpty());
    QTest::keyClick(edit, Qt::Key_1);
    QVERIFY(message->text().contains(first.iconText()));
    QVERIFY(!save->isEnabled() && !box->button(QDialogButtonBox::Ok)->isEnabled());
    clear->click();
    QTest::keyClicks(edit, "Ctrl+");
    QVERIFY(!save->isEnabled() && !box->button(QDialogButtonBox::Ok)->isEnabled());
    // The first valid character of unfinished text must not become a shortcut.
    QVERIFY(row->text(2).isEmpty());
    clear->click();
    QTest::keyClick(edit, Qt::Key_7);
    QCOMPARE(row->text(2), "7");
    QVERIFY(save->isEnabled());
    box->button(QDialogButtonBox::Ok)->click();
    QVERIFY(editor.isVisible() && !editor.savedOnClose());
    QVERIFY(!message->text().isEmpty() && save->isEnabled());
    QVERIFY(bindings.keys.getKey("actionActualPixels").isEmpty());
    editor.reject();
}

void ViewerTest::concurrentShortcuts()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("test.ini");
    ViewerShortcuts active(path);
    auto *toggle = action("actionActualPixels");
    auto *rotate = action("actionRotate");
    active.mouse.registAction("actionActualPixels", toggle, "Image");
    active.keys.registAction("actionRotate", rotate, "Image");
    auto keys(active.keys);
    keys.updateKey("actionRotate", QKeySequence("7"));
    QSettings other(path, QSettings::IniFormat);
    other.setValue("KeyConfig/actionZoom200", "Ctrl+2");
    other.setValue("MouseConfig/actionActualPixels", "Alt+::WheelDown");
    other.sync();
    QVERIFY(active.commit(&ViewerShortcuts::keys, keys));
    QCOMPARE(active.keys.getKey("actionZoom200"), QKeySequence("Ctrl+2"));
    active.reload();
    QCOMPARE(active.mouse.getKey("actionActualPixels").toString(), "Alt+::WheelDown");
    MouseConfigDialog mouse(active.mouse, window, [&](auto &edits) {
        return active.commit(&ViewerShortcuts::mouse, edits);
    });
    auto *box = mouse.findChild<QDialogButtonBox *>();
    auto *save = mouse.findChild<QPushButton *>("saveButton");
    QVERIFY(box && save);
    box->button(QDialogButtonBox::RestoreDefaults)->click();
    QVERIFY(save->isEnabled());
    save->click();
    QVERIFY(!save->isEnabled());
    ViewerShortcuts fresh(path);
    QCOMPARE(fresh.mouse.getKey("actionActualPixels").count(), 0);
    QCOMPARE(fresh.keys.getKey("actionRotate"), QKeySequence("7"));
    QCOMPARE(fresh.keys.getKey("actionZoom200"), QKeySequence("Ctrl+2"));

    keys.updateKey("actionRotate", QKeySequence("5"));
    other.setValue("KeyConfig/actionRotate", "6");
    other.sync();
    QVERIFY(!active.commit(&ViewerShortcuts::keys, keys));
    QCOMPARE(active.keys.getKey("actionRotate"), QKeySequence("7"));
    active.reload();
    QCOMPARE(active.keys.getKey("actionRotate"), QKeySequence("6"));
}

void ViewerTest::retiredLanczosProfile()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings settings(directory.filePath("viewer.ini"), QSettings::IniFormat);
    settings.setValue("Shader/Effect", "CpuLanczos4");
    // Older versions saved an empty value for every unassigned key.
    settings.setValue("KeyConfig/actionShaderCpuLanczos3", "");
    settings.setValue("KeyConfig/actionShaderCpuLanczos4", "Ctrl+Shift+F6");
    settings.setValue("MouseConfig/actionShaderCpuLanczos4", "Alt+::WheelDown");
    settings.setValue("MouseConfig/actionShaderCpuLanczos3", "Ctrl+::WheelUp");
    settings.sync();
    const auto profile = ViewerProfile::read(settings, 1920);
    QCOMPARE(profile.shader.effect, qvEnums::CpuLanczos3);
    profile.write(settings);
    QCOMPARE(settings.value("Shader/Effect").toString(), QString("CpuLanczos3"));
    ViewerShortcuts keys(settings.fileName());
    QCOMPARE(keys.keys.keyMaps().value("actionShaderCpuLanczos3"), QKeySequence("Ctrl+Shift+F6"));
    QCOMPARE(keys.mouse.keyMaps().value("actionShaderCpuLanczos3").toString(), QString("Ctrl+::WheelUp"));
    keys.save();
    QVERIFY(!settings.contains("KeyConfig/actionShaderCpuLanczos4"));
    QVERIFY(!settings.contains("MouseConfig/actionShaderCpuLanczos4"));
    ViewerShortcuts reloaded(settings.fileName());
    QCOMPARE(reloaded.keys.keyMaps().value("actionShaderCpuLanczos3"), QKeySequence("Ctrl+Shift+F6"));
    QCOMPARE(reloaded.mouse.keyMaps().value("actionShaderCpuLanczos3").toString(), QString("Ctrl+::WheelUp"));
}

void ViewerTest::copyPathShortcuts()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings settings(directory.filePath("viewer.ini"), QSettings::IniFormat);
    QKeySequence copy("Ctrl+Shift+C");
    settings.setValue("KeyConfig/actionCopyFile", copy.toString());
    settings.setValue("MouseConfig/actionCopyFile", "Alt+::WheelDown");
    settings.sync();
    ViewerShortcuts migrated(settings.fileName());
    QCOMPARE(migrated.keys.getNameByKey(copy), QString("actionCopyAsPath"));
    QVERIFY(migrated.keys.getKey("actionCopyFile").isEmpty());
    QCOMPARE(migrated.mouse.getKey("actionCopyFile").toString(), QString("Alt+::WheelDown"));
    migrated.save();
    ViewerShortcuts reopened(settings.fileName());
    QCOMPARE(reopened.keys.getNameByKey(copy), QString("actionCopyAsPath"));
    QVERIFY(reopened.keys.getKey("actionCopyFile").isEmpty());

    settings.remove("KeyConfig/actionCopyAsPath");
    settings.setValue("KeyConfig/actionCopyFile", "Ctrl+Alt+C");
    settings.setValue("KeyConfig/actionRotate", copy.toString());
    settings.sync();
    ViewerShortcuts custom(settings.fileName());
    QCOMPARE(custom.keys.getKey("actionCopyFile"), QKeySequence("Ctrl+Alt+C"));
    QCOMPARE(custom.keys.getNameByKey(copy), QString("actionRotate"));
    QVERIFY(custom.keys.getKey("actionCopyAsPath").isEmpty());
    settings.remove("KeyConfig/actionRotate");
    settings.setValue("KeyConfig/actionCopyAsPath", "");
    settings.setValue("KeyConfig/actionCopyFile", copy.toString());
    settings.sync();
    ViewerShortcuts rebound(settings.fileName());
    QCOMPARE(rebound.keys.getNameByKey(copy), QString("actionCopyFile"));
    QVERIFY(rebound.keys.getKey("actionCopyAsPath").isEmpty());
}

void ViewerTest::toggleArea()
{
    auto &bindings = window->shortcuts();
    auto *toggle = action("actionToggleArea");
    QCOMPARE(bindings.keys.actions().value("actionToggleArea"), toggle);
    QCOMPARE(bindings.mouse.actions().value("actionToggleArea"), toggle);
    QVERIFY(toggle->shortcuts().isEmpty());
    QCOMPARE(bindings.mouse.getKey("actionToggleArea").count(), 0);
    bindings.keys.updateKey("actionToggleArea", QKeySequence("Ctrl+Shift+F8"));
    auto restore = qScopeGuard([&] { bindings.keys.updateKey("actionToggleArea", {}); });
    auto *area = action("actionShaderCpuArea");
    for (const auto *name : {"actionShaderCpuEwaLanczosSharp", "actionShaderCpuEwaMitchell", "actionShaderBilinear",
                             "actionShaderCpuSpline36", "actionShaderNearestNeighbor"}) {
        auto *choice = action(name);
        choice->trigger();
        const auto previous = qApp->profile().shader.effect;
        QTest::keyClick(view, Qt::Key_F8, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(area->isChecked());
        QCOMPARE(qApp->profile().shader.effect, qvEnums::CpuArea);
        QCOMPARE(qApp->profile().shader.beforeArea, previous);
        area->trigger();
        toggle->trigger();
        QVERIFY(choice->isChecked());
        QCOMPARE(qApp->profile().shader.effect, previous);
    }
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings settings(directory.filePath("viewer.ini"), QSettings::IniFormat);
    area->trigger();
    qApp->profile().write(settings);
    const auto saved = ViewerProfile::read(settings, 1920);
    QCOMPARE(saved.shader.effect, qvEnums::CpuArea);
    QCOMPARE(saved.shader.beforeArea, qvEnums::NearestNeighbor);
    action("actionShaderCpuBicubic")->trigger();
    toggle->trigger();
    toggle->trigger();
    QVERIFY(action("actionShaderCpuBicubic")->isChecked());
}

void ViewerTest::scalingChoices()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings settings(directory.filePath("viewer.ini"), QSettings::IniFormat);
    QVERIFY(!window->findChild<QAction *>("actionShaderCpuLanczos4"));
    const auto reset = qScopeGuard([&] { action("actionShaderBilinear")->trigger(); });
    auto *toggle = window->shortcuts().keys.actions().value("actionSigmoidalUpscaling");
    QVERIFY(toggle && toggle->isCheckable() && toggle->isChecked());
    QCOMPARE(window->shortcuts().mouse.actions().value("actionSigmoidalUpscaling"), toggle);
    auto *background = window->shortcuts().keys.actions().value("actionBackgroundScaling");
    QVERIFY(background && background->isCheckable() && background->isChecked());
    QCOMPARE(window->shortcuts().mouse.actions().value("actionBackgroundScaling"), background);
    for (const auto *menu : {"menuShader", "menu_Shader"}) {
        auto *list = window->findChild<QMenu *>(menu);
        QVERIFY(list);
        QCOMPARE(list->title().remove('&'), QString("Scaling"));
        QVERIFY(list->toolTipsVisible());
        for (auto *item : list->actions()) {
            if (item->isVisible() && item->objectName().startsWith("actionShader"))
                QVERIFY2(item->toolTip().size() > item->text().size(), qPrintable(item->text()));
        }
        QStringList labels;
        for (auto *item : list->actions())
            if (item->isVisible() && !item->isSeparator())
                labels.append(item->text().remove('&'));
        QCOMPARE(labels, QStringList({"Nearest Neighbor", "Box / Area", "Bilinear", "Bicubic",
                                      "Lanczos3", "EWA LanczosSharp", "Background high-quality scaling"}));
        QVERIFY(list->actions().contains(background));
        QVERIFY(!list->actions().contains(toggle));
    }
    action("actionShaderCpuLanczos3")->trigger();
    background->trigger();
    QVERIFY(!background->isChecked());
    toggle->trigger();
    QVERIFY(!toggle->isChecked());
    QVERIFY(action("actionShaderCpuLanczos3")->isChecked());
    qApp->profile().write(settings);
    QCOMPARE(settings.value("Shader/BackgroundScaling"), QVariant(false));
    QVERIFY(!ViewerProfile::read(settings, 1920).shader.backgroundScaling);
    background->trigger();
    QCOMPARE(settings.value("Shader/SigmoidalUpscaling"), QVariant(false));
    QVERIFY(!ViewerProfile::read(settings, 1920).shader.sigmoid);
    toggle->trigger();
    auto &keys = window->shortcuts().keys;
    auto *mitchell = action("actionShaderCpuEwaMitchell");
    QCOMPARE(mitchell->text(), QString("EWA Mitchell"));
    QVERIFY(mitchell->shortcuts().isEmpty() && keys.getKey(mitchell->objectName()).isEmpty());
    keys.updateKey(mitchell->objectName(), QKeySequence("Ctrl+Shift+F6"));
    window->resetShortcutKeys();
    const auto unbind = qScopeGuard([&] {
        keys.updateKey(mitchell->objectName(), {});
        window->resetShortcutKeys();
    });
    QTest::keyClick(view, Qt::Key_F6, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(qApp->profile().shader.effect, qvEnums::CpuEwaMitchell);
    QVERIFY(mitchell->isChecked());
    for (const auto *name : {"CpuSpline16", "CpuSpline36", "CpuMks2021", "CpuEwaLanczosSharp",
                             "CpuEwaRobidouxSharp", "CpuEwaMitchell", "CpuArea"}) {
        const auto id = QStringLiteral("actionShader") + name;
        auto *choice = window->shortcuts().keys.actions().value(id);
        QVERIFY2(choice, name);
        QCOMPARE(window->shortcuts().mouse.actions().value(id), choice);
        for (const auto *menu : {"menuShader", "menu_Shader"}) {
            auto *list = window->findChild<QMenu *>(menu);
            const bool shown = id == "actionShaderCpuEwaLanczosSharp" || id == "actionShaderCpuArea";
            QCOMPARE(list->actions().contains(choice), shown);
        }
        choice->trigger();
        QVERIFY(choice->isChecked());
        QVERIFY(toggle->isChecked());
        QVERIFY(background->isChecked());
        qApp->profile().write(settings);
        QVERIFY(ViewerProfile::read(settings, 1920).shader.sigmoid);
        QVERIFY(ViewerProfile::read(settings, 1920).shader.backgroundScaling);
        QCOMPARE(settings.value("Shader/Effect").toString(), QString::fromLatin1(name));
        QCOMPARE(ViewerProfile::read(settings, 1920).shader.effect, qApp->profile().shader.effect);
    }
}

void ViewerTest::isolatedProfile()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings settings(directory.filePath("viewer.ini"), QSettings::IniFormat);
    const auto defaults = ViewerProfile::read(settings, 1920);
    QCOMPARE(defaults.decode.textureLimit, 4096);
    QCOMPARE(ViewerProfile::read(settings, 3840).decode.textureLimit, 8064);
    settings.setValue("View/ImageFitMode", "NotAFitMode");
    settings.setValue("View/BackgroundColor", "invalid");
    settings.setValue("View/HowToLoadSVG", "qsvg");
    settings.setValue("View/HideMenuBarParmanently", true);
    settings.setValue("File/MaxBookmarkCount", -1);
    settings.setValue("File/MaxHistoryCount", -5);
    settings.setValue("Extension/Custom", "preserved");
    auto profile = ViewerProfile::read(settings, 1920);
    QCOMPARE(profile.view.fitMode, defaults.view.fitMode);
    QCOMPARE(profile.view.background, defaults.view.background);
    QCOMPARE(profile.decode.svg, QString("qtsvg"));
    QVERIFY(profile.window.hideMenuBarPermanently);
    QCOMPARE(profile.history.limit, 0);
    QCOMPARE(profile.bookmarks.limit, 0);
    profile.bookmarks.remember("book");
    QVERIFY(profile.bookmarks.items.isEmpty());

    profile.write(settings);
    QVERIFY(!settings.contains("Catalog/CatalogDatabasePath"));
    QCOMPARE(settings.value("Extension/Custom").toString(), QString("preserved"));
    QCOMPARE(settings.value("View/ImageFitMode").toString(), QString("FitToRect"));
    QCOMPARE(settings.value("View/HowToLoadSVG").toString(), QString("qtsvg"));
    QVERIFY(settings.value("View/HideMenuBarParmanently").toBool());
}

void ViewerTest::recentPaths()
{
    RecentPaths history{2, {}};
    RecentPaths bookmarks{20, {}};
    const QString path = "shelf/one.cbz::page1.png";
    for (const auto &item : QStringList{path, "two", QDir::toNativeSeparators(path), "three"}) {
        history.remember(item);
        bookmarks.remember(item);
    }
    QCOMPARE(history.items, QStringList({"three", path}));
    QCOMPARE(bookmarks.items, QStringList({"three", path, "two"}));
    history.limit = 0;
    history.remember("four");
    QVERIFY(history.items.isEmpty());
}

void ViewerTest::historyMenu()
{
    auto &profile = qApp->profile();
    const auto history = profile.history;
    const auto bookmarks = profile.bookmarks;
    auto *recent = window->findChild<QMenu *>("menuHistory");
    auto *saved = window->findChild<QMenu *>("menuLoadBookmark");
    QVERIFY(recent && saved);
    const auto restore = qScopeGuard([&] {
        profile.history = history;
        profile.bookmarks = bookmarks;
        recent->hide();
        saved->hide();
    });
    const QString path = "shelf/one & two.cbz";
    profile.history.remember(path);
    profile.bookmarks.remember(path);
    for (auto *menu : {recent, saved}) {
        menu->popup(window->pos());
        QVERIFY(!menu->actions().isEmpty());
        QCOMPARE(menu->actions().first()->data().toString(), path);
        QVERIFY(menu->actions().first()->text().contains("one && two.cbz"));
        menu->hide();
    }

    profile.history.items.clear();
    recent->popup(window->pos());
    QVERIFY(recent->actions().isEmpty());
}

#ifdef Q_OS_WIN
void ViewerTest::programFilesLocation()
{
    const auto programFiles = qEnvironmentVariable("ProgramFiles");
    QVERIFY(!programFiles.isEmpty());
    QCOMPARE(QVApplication::settingsDirectory(QDir(programFiles).filePath("QuickViewer")),
             QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    QCOMPARE(QVApplication::settingsDirectory(root()), root());
    const QString base = "C:\\Program Files";
    QVERIFY(QVApplication::isProgramFilesDirectory("c:/program files/QuickViewer", base));
    QVERIFY(!QVApplication::isProgramFilesDirectory("C:/Program Files Backup/QuickViewer", base));
    QVERIFY(!QVApplication::isProgramFilesDirectory("C:/Portable/QuickViewer", QString()));
    QVERIFY(!QVApplication::isProgramFilesDirectory("C:/Users/Test/AppData/Local/Programs/QuickViewer", base));
}

#endif

static void reassignZoomKey(MainWindow *window, const QString &mode)
{
    auto *dialog = qobject_cast<KeyConfigDialog *>(QApplication::activeModalWidget());
    QVERIFY(dialog);
    auto close = qScopeGuard([&] { if (dialog->isVisible()) dialog->reject(); });
    auto *tree = dialog->findChild<QTreeWidget *>();
    auto *edit = dialog->findChild<QLineEdit *>("shortcutEdit");
    auto *buttons = dialog->findChild<QDialogButtonBox *>();
    auto *capture = dialog->findChild<QPushButton *>("recordButton");
    auto *save = dialog->findChild<QPushButton *>("saveButton");
    auto *clear = dialog->findChild<QPushButton *>("clearButton");
    auto *notice = dialog->findChild<QLabel *>("warningLabel");
    QVERIFY(tree && edit && buttons && capture && save && clear && notice);
    const auto select = [&](const char *id) {
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            auto *item = tree->topLevelItem(i);
            if (item->data(0, Qt::UserRole).toString() == id) {
                tree->setCurrentItem(item);
                return true;
            }
        }
        return false;
    };
    QVERIFY(select("actionActualPixels"));
    QCOMPARE(edit->text(), "1");
    QVERIFY(!save->isEnabled());
    if (mode == "shortcut-typed") {
        edit->selectAll();
        QTest::keyClick(edit, Qt::Key_Backspace);
    } else {
        QTest::mouseClick(clear, Qt::LeftButton);
    }
    QVERIFY(tree->currentItem()->text(2).isEmpty());
    QVERIFY(save->isEnabled());
    QVERIFY(select("actionZoom100"));
    QVERIFY(edit->text().isEmpty());
    if (mode != "shortcut-typed")
        QTest::mouseClick(capture, Qt::LeftButton);
    QTest::keyClick(edit, Qt::Key_1);
    QCOMPARE(tree->currentItem()->text(2), "1");
    QVERIFY(tree->currentItem()->font(1).bold());
    if (mode == "shortcut-save") {
        QTest::mouseClick(save, Qt::LeftButton);
        QVERIFY(dialog->isVisible() && !save->isEnabled());
        QVERIFY(!capture->isChecked());
        QVERIFY(!tree->currentItem()->font(1).bold());
        QCOMPARE(notice->text(), QCoreApplication::translate("ShortcutDialog", "Shortcuts saved."));
        QVERIFY(dialog->grab().save(root() + "/shortcut-saved.png"));
        QCOMPARE(window->shortcuts().keys.getKey("actionZoom100"), QKeySequence("1"));
        QSettings disk(root() + "/quickviewer.ini", QSettings::IniFormat);
        QCOMPARE(disk.value("KeyConfig/actionZoom100").toString(), "1");
        QTest::mouseClick(clear, Qt::LeftButton);
        QVERIFY(save->isEnabled());
        QCOMPARE(notice->text(), QCoreApplication::translate("ShortcutDialog", "Unsaved changes. Save keeps this dialog open."));
        QTest::mouseClick(buttons->button(QDialogButtonBox::Cancel), Qt::LeftButton);
        QCOMPARE(dialog->result(), int(QDialog::Rejected));
        return;
    }
    QTest::mouseClick(buttons->button(QDialogButtonBox::Ok), Qt::LeftButton);
    QCOMPARE(dialog->result(), int(QDialog::Accepted));
}

void ViewerTest::restartSession()
{
    const auto mode = qEnvironmentVariable("QV_TEST_RESTART");
    if (mode.isEmpty()) {
        QVERIFY(QFileInfo(qApp->catalogDatabasePath()).size() > 0);
        return;
    }
    if (mode.startsWith("shortcut-")) {
        const auto ini = root() + "/quickviewer.ini";
        if (mode == "shortcut-stale") {
            // Another viewer saves the reassignment while this window is open.
            QSettings other(ini, QSettings::IniFormat);
            other.setValue("KeyConfig/actionActualPixels", "");
            other.setValue("KeyConfig/actionZoom100", "1");
            other.sync();
            QCOMPARE(other.status(), QSettings::NoError);
            return;
        }
        if (mode != "shortcut-reopen") {
            QCOMPARE(action("actionActualPixels")->shortcut(), QKeySequence("1"));
            QTimer::singleShot(0, window, [&] { reassignZoomKey(window, mode); });
            action("actionOpenKeyConfig")->trigger();
            if (QTest::currentTestFailed())
                return;
        }
        QCOMPARE(action("actionZoom100")->shortcut(), QKeySequence("1"));
        QVERIFY(action("actionActualPixels")->shortcuts().isEmpty());
        QSignalSpy zoom(action("actionZoom100"), &QAction::triggered);
        QSignalSpy policy(action("actionActualPixels"), &QAction::triggered);
        QTest::keyClick(view, Qt::Key_1);
        QCOMPARE(zoom.count(), 1);
        QCOMPARE(policy.count(), 0);
        const QSettings saved(ini, QSettings::IniFormat);
        QCOMPARE(saved.value("KeyConfig/actionZoom100").toString(), "1");
        QVERIFY(saved.value("KeyConfig/actionActualPixels").toString().isEmpty());
        return;
    }
    if (mode.startsWith("small-fullscreen")) {
        QTRY_VERIFY(window->isFullScreen());
        QCOMPARE(view->devicePixelRatioF(), mode.endsWith("-scaled") ? 1.5 : 1.0);
        QVERIFY(action(mode == "small-fullscreen-window" ? "actionFitToWindow" : "actionFitToWidth")->isChecked());
        QTRY_COMPARE(view->pages().size(), 1);
        const auto bounds = view->viewportTransform().mapRect(view->pages().front().bounds());
        QCOMPARE((bounds.size() * view->devicePixelRatioF()).toSize(), QSize(80, 64));
        const auto middle = QRectF(view->viewport()->rect()).center();
        QVERIFY(qAbs(bounds.center().x() - middle.x()) <= 1);
        QVERIFY(qAbs(bounds.center().y() - middle.y()) <= 1);
        QCOMPARE(center(), pageColor(1));
        return;
    }
    if (mode == "print-size" || mode == "height-fit") {
        QTRY_VERIFY(!view->pages().empty());
        const auto &page = view->pages().front();
        const auto *screen = view->screen();
        QCOMPARE(view->devicePixelRatioF(), qEnvironmentVariable("QT_SCALE_FACTOR").toDouble());
        const auto onScreen = [&] {
            return view->viewportTransform().mapRect(page.bounds()).size() * view->devicePixelRatioF();
        };
        if (mode == "print-size") {
            QVERIFY(action("actionFitToRealSize")->isChecked());
            // The test BMP describes one inch on each axis. Recover physical
            // pixels from the displayed item independently of the layout.
            const auto pixels = screen->size() * screen->devicePixelRatio();
            const auto mm = screen->physicalSize();
            const QSizeF inch(25.4 * pixels.width() / mm.width(), 25.4 * pixels.height() / mm.height());
            QTRY_VERIFY(qAbs(onScreen().width() - inch.width()) <= 1);
            QVERIFY(qAbs(onScreen().height() - inch.height()) <= 1);
            qInfo() << "One inch in physical pixels" << onScreen() << "expected" << inch
                    << "display scale" << view->devicePixelRatioF();
            QTest::keyClick(view, Qt::Key_F6, Qt::ControlModifier | Qt::ShiftModifier);
        }
        QTRY_VERIFY(action("actionFitToHeight")->isChecked());
        QTRY_COMPARE(qRound(onScreen().height()), qRound(view->viewport()->height() * view->devicePixelRatioF()));
        return;
    }
    const auto path = mode == "empty-db" ? root() + "/custom/empty.db" : root() + "/別の場所/books.db";
    if (mode.startsWith("custom-profile") || mode == "select-text" || mode == "reload-text") {
        // A slow worker can still be decoding when the test starts. Close
        // after the requested image appears without waiting for its index.
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        if (!pages->currentPageCount()) {
            QSignalSpy visible(pages, &PageManager::firstImageReady);
            QVERIFY(visible.wait());
        }
        QCOMPARE(pages->currentPageName(), QString("a.bmp"));
    }
    if (mode == "select-text" || mode == "reload-text") {
        auto *languages = window->findChild<QMenu *>("menuChange_Language");
        auto *files = window->findChild<QMenu *>("menuFile");
        QVERIFY(languages && files && !languages->actions().isEmpty());
        auto *useText = languages->actions().last();
        if (mode == "select-text") {
            QVERIFY(!useText->isChecked());
            useText->trigger();
        }
        QVERIFY(useText->isChecked());
        QVERIFY(qApp->languageSelector()->ForceUseText());
        QCOMPARE(files->title(), QString("Local text"));
        return;
    }
    if (mode == "renderer-auto" || mode == "renderer-explicit") {
        QVERIFY(qApp->profile().ui.direct2D);
        // The test forces the offscreen integration on the command line.
        // Check the selection made before Qt parsed that argument.
        QCOMPARE(QGuiApplication::platformName(), QString("offscreen"));
        QCOMPARE(qEnvironmentVariable("QT_QPA_PLATFORM"),
                 mode == "renderer-explicit" ? QString("offscreen") : QString("direct2d"));
        return;
    }
    if (mode.startsWith("custom-profile")) {
        QCOMPARE(qApp->profile().view.fitMode, qvEnums::FitToWidth);
        QCOMPARE(qApp->profile().view.background, QColor(0x33, 0x66, 0x99));
        QCOMPARE(qApp->profile().decode.svg, QString("qtsvg"));
        QVERIFY(qApp->profile().window.hideMenuBarPermanently);
        QVERIFY(qApp->profile().slideshow.random);
        QCOMPARE(qApp->profile().window.titleFormat, QString("Album %f"));
        QCOMPARE(qApp->profile().history.limit, 17);
        QCOMPARE(qApp->profile().bookmarks.items, QStringList({"one.cbz", "two.7z"}));
        QCOMPARE(window->shortcuts().keys.keyMaps().value("actionRotate"), QKeySequence("Ctrl+Shift+R"));
        QCOMPARE(window->shortcuts().mouse.keyMaps().value("actionNextPage").toString(),
                 QString("Alt+::WheelDown"));
        return;
    }
    if (mode == "limits") {
        QVERIFY(qApp->profile().cache.volumes >= 1);
        QVERIFY(qApp->profile().cache.images >= 4);
        QVERIFY(qApp->profile().decode.textureLimit >= 1024);
        return;
    }
    if (mode == "write-path") {
        qApp->profile().catalog.databasePath = path;
        QCOMPARE(QDir::fromNativeSeparators(qApp->catalogDatabasePath()), path);
        return;
    }
    if (mode == "read-path" || mode == "check-path" || mode == "empty-db") {
        QCOMPARE(QDir::fromNativeSeparators(qApp->catalogDatabasePath()), path);
        QVERIFY(QFileInfo(path).size() > 0);
        auto *catalogs = window->findChild<ThumbnailManager *>();
        QVERIFY(catalogs);
        CatalogRecord request{};
        if (mode == "check-path") {
            QCOMPARE(catalogs->catalogs().size(), 1);
            return;
        }
        request.name = "Restart";
        request.path = root() + "/pages";
        auto *job = indexCatalog(catalogs, request);
        QVERIFY(job);
        QVERIFY(job->future().resultCount() == 1 && job->result().created);
        return;
    }

    auto *folder = window->findChild<FolderWindow *>();
    auto *splitter = window->findChild<QSplitter *>("catalogSplitter");
    QVERIFY(folder && splitter && folder->isVisible());
    QVERIFY(qApp->profile().window.restore);
    const QSize normal(680, 530);
    if (mode == "set-window") {
        window->resize(normal);
        QTRY_COMPARE(window->size(), normal);
        splitter->setSizes({235, splitter->width() - 235 - splitter->handleWidth()});
        QTRY_COMPARE(folder->width(), 235);
        action("actionSortByModifiedTimeDescending")->trigger();
        return;
    }

    if (mode == "by-time") {
        QCOMPARE(window->property("firstSize").toSize(), normal);
        QVERIFY(action("actionSortByModifiedTimeDescending")->isChecked());
    } else {
        QVERIFY(window->property("firstMaximized").toBool());
        QVERIFY(window->isMaximized());
        QVERIFY(action("actionSortByFileSize")->isChecked());
    }
    QTRY_COMPARE(folder->width(), 235);
    auto *manager = window->findChild<PageManager *>();
    QVERIFY(manager);
    QTRY_COMPARE(manager->currentPageName(), QString("a.bmp"));
    const auto p = view->viewport()->rect().center();
    QWheelEvent wheel(p, view->viewport()->mapToGlobal(p), {}, QPoint(0, -120),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(view->viewport(), &wheel);
    // Both sorts put c.bmp next. Name order would choose b.bmp.
    QTRY_COMPARE(manager->currentPageName(), QString("c.bmp"));
    QTRY_COMPARE(center(), pageColor(3));
    if (mode == "by-time") {
        action("actionSortByFileSize")->trigger();
        window->showMaximized();
        QTRY_VERIFY(window->isMaximized());
        QTRY_COMPARE(folder->width(), 235);
    }
}

void ViewerTest::relaunch_data()
{
    QTest::addColumn<QStringList>("steps");
    QTest::newRow("window-and-sort") << QStringList{"set-window", "by-time", "by-size", "by-size-again"};
    QTest::newRow("catalog") << QStringList{"write-path", "read-path", "check-path"};
    QTest::newRow("invalid-settings") << QStringList{"limits"};
    QTest::newRow("custom-profile") << QStringList{"custom-profile", "custom-profile-again"};
    QTest::newRow("shortcut-typed") << QStringList{"shortcut-typed", "shortcut-reopen"};
    QTest::newRow("shortcut-record") << QStringList{"shortcut-record", "shortcut-reopen"};
    QTest::newRow("shortcut-save") << QStringList{"shortcut-save", "shortcut-reopen"};
    QTest::newRow("shortcut-stale") << QStringList{"shortcut-stale", "shortcut-reopen"};
    QTest::newRow("small-fullscreen") << QStringList{"small-fullscreen", "small-fullscreen-scaled"};
    QTest::newRow("small-fullscreen-window") << QStringList{"small-fullscreen-window"};
    QTest::newRow("physical-size") << QStringList{"print-size", "height-fit"};
    QTest::newRow("renderer") << QStringList{"renderer-explicit", "renderer-auto"};
    QTest::newRow("text-translation") << QStringList{"select-text", "reload-text"};
    QTest::newRow("empty-catalog") << QStringList{"empty-db"};
}

void ViewerTest::relaunch()
{
    QFETCH(QStringList, steps);
    const bool renderer = steps.first() == "renderer-explicit";
    const QDir profile(root() + "/restart-" + QTest::currentDataTag() + (renderer ? QStringLiteral("-描画") : QString()));
    QVERIFY(profile.mkpath("pages"));
    const auto program = profile.filePath("tst_viewer.exe");
    QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), program));
    // Invoke-QtTest places the selected MSVC runtime beside the driver.
    // Keep the same runtime for each isolated copy, including Debug.
    const QDir driver(root());
    for (const auto &dll : driver.entryList({"*.dll"}, QDir::Files))
        QVERIFY(QFile::copy(driver.filePath(dll), profile.filePath(dll)));
    auto image = [&](const QString &file, int index, int rank) {
        QImage page(64 + rank * 16, 64, QImage::Format_RGB32);
        page.fill(pageColor(index));
        QFile out(profile.filePath("pages/" + file));
        return out.open(QIODevice::WriteOnly) && page.save(&out, "BMP") && out.flush()
            && out.setFileTime(QDateTime::currentDateTimeUtc().addDays(-rank), QFile::FileModificationTime);
    };
    QVERIFY(image("a.bmp", 1, 1));
    QVERIFY(image("b.bmp", 2, 3));
    QVERIFY(image("c.bmp", 3, 2));
    const auto ini = profile.filePath("quickviewer.ini");
    const auto limits = steps.first() == "limits";
    QByteArray settings = "[File]\nProhibitMultipleRunning=false\n"
                          "[Folder]\nSaveFolderViewWidth=true\nOpenVolumeWithProgress=false\n"
                          "[WindowState]\nRestoreWindowState=true\n[View]\n";
    if (limits)
        settings += "ShowOptionViewOnStartup=NoViewStartup\nMaxTextureSize=0\nMaxVolumesCache=0\nMaxImagesCache=0\n";
    else if (steps.first().startsWith("small-fullscreen")) {
        settings.replace("RestoreWindowState=true", "RestoreWindowState=false\nBeginAsFullscreen=true");
        settings += "ShowOptionViewOnStartup=NoViewStartup\nFitting=true\nDualView=false\n"
                    "DontEnlargeSmallImagesOnFitting=true\nHideScrollBarInFullscreen=true\n";
        if (steps.first() == "small-fullscreen")
            settings += "ImageFitMode=FitToWidth\n";
    } else
        settings += "ShowOptionViewOnStartup=FolderStartup\n";
    if (renderer)
        settings += "UseDirect2D=true\n";
    if (steps.first().startsWith("shortcut-"))
        settings += "[KeyConfig]\nactionActualPixels=1\nactionZoom100=\n";
    if (steps.first() == "print-size") {
        QImage inch(254, 127, QImage::Format_RGB32);
        inch.fill(Qt::cyan);
        inch.setDotsPerMeterX(10000);
        inch.setDotsPerMeterY(5000);
        QVERIFY(inch.save(profile.filePath("pages/a.bmp")));
        settings += "ImageFitMode=FitToRealSize\nDontEnlargeSmallImagesOnFitting=false\n"
                    "[KeyConfig]\nactionFitToHeight=Ctrl+Shift+F6\n";
    }
    if (steps.first() == "select-text") {
        settings += "[Others]\nUiLanguage=English\n";
        QVERIFY(profile.mkpath("translations"));
        QVERIFY(writeBytes(profile.filePath("translations/languages.ini"),
                           "[QLanguageSelector]\nReverseFile=Reverse.txt\n[English]\n"
                           "Code=en\nCaption=English\nTextFile=English.txt\n"));
        QVERIFY(writeBytes(profile.filePath("translations/Reverse.txt"), "[MainWindow]\nmenu=&File\n"));
        QVERIFY(writeBytes(profile.filePath("translations/English.txt"), "[MainWindow]\nmenu=Local text\n"));
    }
    if (steps.first() == "empty-db") {
        QVERIFY(profile.mkpath("custom"));
        QVERIFY(writeBytes(profile.filePath("custom/empty.db"), {}));
        settings += "[Catalog]\nCatalogDatabasePath=custom/empty.db\n";
    }
    const bool custom = steps.first() == "custom-profile";
    if (custom) {
        settings += "ImageFitMode=FitToWidth\nBackgroundColor=ff336699\nHowToLoadSVG=qsvg\n"
                    "HideMenuBarParmanently=true\nSlideshowRandomly=true\nTitleTextFormat=Album %f\n"
                    "[KeyConfig]\nactionRotate=Ctrl+Shift+R\n[MouseConfig]\nactionNextPage=Alt+::WheelDown\n"
                    "[Extra]\nKeepMe=custom\n";
        settings.replace("[File]\n", "[File]\nMaxHistoryCount=17\nBookmarks=one.cbz, two.7z\n");
    }
    QVERIFY(writeBytes(ini, settings));
    for (const auto &step : steps) {
        QProcess child;
        child.setProgram(program);
        child.setWorkingDirectory(profile.path());
        child.setProcessChannelMode(QProcess::MergedChannels);
        child.setStandardOutputFile(profile.filePath(step + ".log"));
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("QV_TEST_VIEWER", profile.path());
        env.insert("QV_TEST_RESTART", step);
        if (step.startsWith("small-fullscreen"))
            env.insert("QT_SCALE_FACTOR", step.endsWith("-scaled") ? "1.5" : "1");
        else if (steps.first() == "print-size")
            env.insert("QT_SCALE_FACTOR", "1.5");
        if (step == "renderer-auto")
            env.remove("QT_QPA_PLATFORM");
        child.setProcessEnvironment(env);
        if (renderer)
            child.setArguments({"-platform", "offscreen"});
        else if (!limits)
            child.setArguments({profile.filePath("pages/a.bmp")});
        child.start();
        QVERIFY2(child.waitForStarted(5000), qPrintable(child.errorString()));
        if (!child.waitForFinished(35000)) {
            child.kill();
            child.waitForFinished(5000);
            QFAIL(qPrintable("Restart stalled in " + step));
        }
        for (const auto &name : {"viewer.xml", "viewer.json", "closed.json", "quickviewer.ini"}) {
            const auto source = profile.filePath(name);
            if (QFileInfo::exists(source))
                QVERIFY(QFile::copy(source, profile.filePath(step + "-" + name)));
        }
        QVERIFY2(child.exitStatus() == QProcess::NormalExit && !child.exitCode(),
                 qPrintable("Check " + profile.filePath(step + ".log")));
        QSettings saved(ini, QSettings::IniFormat);
        if (custom || steps.first() == "select-text") {
            // These sessions exit immediately, potentially before the
            // folder worker has delivered the sorted list.
            QCOMPARE(saved.value("File/History").toStringList(), QStringList{profile.filePath("pages")});
        }
        if (custom) {
            QCOMPARE(saved.value("View/HowToLoadSVG").toString(), QString("qtsvg"));
            QCOMPARE(saved.value("Extra/KeepMe").toString(), QString("custom"));
            QVERIFY(!saved.contains("Catalog/CatalogDatabasePath"));
        }
    }
}
