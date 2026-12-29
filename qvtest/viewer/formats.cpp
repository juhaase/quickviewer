#include "tst_viewer.h"
#include "fileassocdialog.h"
#include "fileloaderdirectory.h"
#include "imageformats.h"
#include <QImageReader>
#include <memory>

using namespace ViewerFixtures;

void ViewerTest::fileDialogFormats()
{
    const auto initial = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const auto restore = qScopeGuard([&] { QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, initial); });
    QStringList filters;
    QTimer::singleShot(0, this, [&] {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        if (dialog) {
            filters = dialog->nameFilters();
            dialog->reject();
        }
    });
    action("actionOpenFolder")->trigger();
    QCOMPARE(filters.size(), 3);
    const auto patterns = [](const QString &filter) {
        return filter.section('(', 1).section(')', 0, 0).split(' ', Qt::SkipEmptyParts);
    };
    const auto images = patterns(filters[1]);
    const auto archives = patterns(filters[2]);
    auto supported = QImageReader::supportedImageFormats();
    supported << "jif" << "jfif" << "jfi";
    for (const auto &ext : supported) {
        const auto pattern = "*." + QString::fromLatin1(ext);
        QVERIFY2(images.contains(pattern), qPrintable(pattern));
    }
    for (const auto &pattern : images)
        QVERIFY2(ImageFormats::isImage(pattern), qPrintable(pattern));
    for (const auto &ext : IFileLoader::archiveExtensions())
        QVERIFY2(archives.contains("*." + ext), qPrintable(ext));
    QCOMPARE(archives.size(), IFileLoader::archiveExtensions().size());
    measurements["imageFilters"] = QJsonArray::fromStringList(images);
}

void ViewerTest::catalogFileSuffixes()
{
    QVERIFY(!ImageFormats::isImage("folder/notjpg"));
    QVERIFY(ImageFormats::hint("textjpg").isEmpty());
    QVERIFY(!ImageFormats::hasRawMetadata("testDNG"));
    QVERIFY(ImageFormats::isImage("cover.JFIF"));
    QCOMPARE(ImageFormats::hint("cover.JIF"), QByteArray("jpg"));
}

void ViewerTest::fileAssociationFormats()
{
    const auto previous = FileAssocDialog::RegFormat;
    FileAssocDialog::RegFormat = QSettings::IniFormat;
    const auto restore = qScopeGuard([&] { FileAssocDialog::RegFormat = previous; });
    FileAssocDialog dialog;
    dialog.selectAllFormats();
    const auto selected = dialog.enumrateFormats();
    for (auto type : {"Dds", "Apng", "Tga", "WebP"}) {
        const bool available = QImageReader::supportedImageFormats().contains(QByteArray(type).toLower());
        QCOMPARE(selected.contains(type), available);
    }
    QCOMPARE(selected.contains("RawNicon"), QImageReader::supportedImageFormats().contains("nef"));
    QCOMPARE(selected.contains("RawCanon"), QImageReader::supportedImageFormats().contains("cr2")
             || QImageReader::supportedImageFormats().contains("crw"));
}

void ViewerTest::selectAssociations()
{
    // All three QSettings stores are ordinary files in the disposable profile.
    const auto previous = FileAssocDialog::RegFormat;
    FileAssocDialog::RegFormat = QSettings::IniFormat;
    const auto restore = qScopeGuard([&] { FileAssocDialog::RegFormat = previous; });
    const QString software = "HKEY_CURRENT_USER\\Software\\";
    QSettings settings(software + "QuickViewer", QSettings::IniFormat);
    QSettings classes(software + "Classes", QSettings::IniFormat);
    QSettings registered(software + "RegisteredApplications", QSettings::IniFormat);
    for (auto *store : {&settings, &classes, &registered})
        QVERIFY(QDir::fromNativeSeparators(store->fileName()).startsWith(root() + '/'));
    settings.setValue("unrelated", "keep");
    classes.setValue("OtherProgram/name", "keep");
    registered.setValue("OtherProgram", "keep");
    FileAssocDialog dialog;
    QVERIFY(dialog.registEntries({"Jpeg", "Png"}));
    QCOMPARE(settings.value("Capabilities/FileAssociations/.jpg").toString(), QString("QuickViewer.AssocFile.Jpeg"));
    QCOMPARE(settings.value("Capabilities/FileAssociations/.png").toString(), QString("QuickViewer.AssocFile.Png"));
    QVERIFY(registered.contains("QuickViewer"));
    QVERIFY(dialog.registEntries({"Jpeg"}));
    QVERIFY(!settings.contains("Capabilities/FileAssociations/.png"));
    QVERIFY(!classes.childGroups().contains("QuickViewer.AssocFile.Png"));
    FileAssocDialog reopened;
    QCOMPARE(reopened.enumrateFormats(), QStringList{"Jpeg"});
    QVERIFY(dialog.registEntries({}));
    QVERIFY(!registered.contains("QuickViewer"));
    QVERIFY(!classes.childGroups().contains("QuickViewer.AssocFile.Jpeg"));
    QVERIFY(!settings.childGroups().contains("Capabilities"));
    QCOMPARE(settings.value("unrelated").toString(), QString("keep"));
    QCOMPARE(classes.value("OtherProgram/name").toString(), QString("keep"));
    QCOMPARE(registered.value("OtherProgram").toString(), QString("keep"));
}

void ViewerTest::fileMetadataSize_data()
{
    QTest::addColumn<QString>("suffix");
    for (auto extension : {"jpg", "JPEG", "Jif", "jfif", "JFI"})
        QTest::newRow(extension) << QString::fromLatin1(extension);
}

void ViewerTest::fileMetadataSize()
{
    QFETCH(QString, suffix);
    const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(folder.mkpath("."));
    const QString file = "camera." + suffix;
    QVERIFY(writeBytes(folder.filePath(file), taggedJpeg(6)));
    VolumeManager volume(std::make_unique<FileLoaderDirectory>(nullptr, folder.path()), volumeOptions());
    QvImageMetadata metadata(&volume, file);
    QCOMPARE(metadata.getDimension(), QSize(64, 96));
    QCOMPARE(metadata.getDimension(), QSize(64, 96));
}
