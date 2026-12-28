#include <QString>
#include <QtTest>
#include <QCoreApplication>
#include <QImageReader>
#include "fileloader7zarchive.h"
#include "fileloaderdirectory.h"
#include "fileloaderrararchive.h"
#include "../unrar/rarextractor.h"
#include "testruntime.h"

#define DATAPATH SRCDIR "data/"

/**
 * @brief The FileLoaderTest class
 *
 * zip loading check with FileLoader7zArchive.
 *
 * there are 4 test archive with 2 options
 * File name character encoding:
 *      mbcs:      no encoding, Depends on the system
 *      utf8:      encoding by UTF-8
 * File content codecs:
 *      deflate:   compression algorithm of regular zip archive
 *      deflate64: new algorithm added to recent zip archive
 */
class FileLoaderTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(FileLoader7zArchive::initializeLib());
        checkLoadedModule("7z.dll");
    }
    void cleanupTestCase() { FileLoader7zArchive::uninitializeLib(); }
    void classifyBeforeDiscovery()
    {
        QVERIFY(IFileLoader::isAnimatedImageFile("preview.GIF"));
        QVERIFY(IFileLoader::isExifJpegImageFile("preview.JPEG"));
        QVERIFY(IFileLoader::isExifRawImageFile("preview.TIFF"));
        QVERIFY(IFileLoader::isImageFile("preview.jfi"));
        QVERIFY(!IFileLoader::isImageFile("preview.txt"));
    }
    void folderSnapshots()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkpath("sub/empty"));
        auto save = [&](const QString &file, int length) {
            QFile output(dir.filePath(file));
            return output.open(QIODevice::WriteOnly) && output.write(QByteArray(length, 'A')) == length;
        };
        QVERIFY(save("1.png", 13));
        QVERIFY(save("notes.txt", 5));
        QVERIFY(save("set.cbz", 10));
        QVERIFY(save("sub/2.png", 17));
        FileLoaderDirectory folder(nullptr, dir.path());
        QCOMPARE(folder.contents(), QStringList{"1.png"});
        QVERIFY(folder.subArchives().contains("set.cbz"));
        QVERIFY(folder.subArchives().contains("sub"));
        QCOMPARE(folder.listing().directories.size(), 1);
        QCOMPARE(folder.listing().versions.value("1.png").first, 13);
        const auto snapshot = FileLoaderDirectory::scan(dir.path(), true);
        QCOMPARE(snapshot.images, (QStringList{"1.png", QDir::toNativeSeparators("sub/2.png")}));
        QCOMPARE(snapshot.directories.size(), 3);
        QVERIFY(snapshot.directories.contains(dir.filePath("sub/empty")));
        QVERIFY(QFile::remove(dir.filePath("1.png")));
        QMutex mutex;
        QVERIFY(folder.getFile("1.png", mutex).isEmpty());
        QVERIFY(FileLoaderDirectory::scan(dir.path(), false).images.isEmpty());
        QVERIFY(QFile::remove(dir.filePath("notes.txt")));
        QVERIFY(QFile::remove(dir.filePath("set.cbz")));
        FileLoaderDirectory wrapper(nullptr, dir.path());
        QCOMPARE(wrapper.realVolumePath(), dir.filePath("sub"));
        QCOMPARE(wrapper.contents(), QStringList{"2.png"});
    }

    void optionalFormats()
    {
        const auto supported = QImageReader::supportedImageFormats();
        for (const QByteArray ext : {"jxl", "heic", "heif", "avif"}) {
            const char *key = ext == "jxl" ? "QV_TEST_JXL_ENABLED" : "QV_TEST_HEIF_ENABLED";
            if (!qEnvironmentVariableIsSet(key))
                continue;
            const bool enabled = qEnvironmentVariableIntValue(key) != 0;
            QCOMPARE(supported.contains(ext), enabled);
            QCOMPARE(IFileLoader::isImageFile("preview." + QString::fromLatin1(ext)), enabled);
        }
    }
    void rarEntries();
    void closeRar();
#ifdef Q_OS_WIN
    void renameOpenRar();
#endif
    void rejectInvalidRar();
    void rejectInvalid7z();
    void solidArchive();
    void compatibility_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QString>("format");
        auto row = [](const char *name, const char *format) {
            QTest::newRow(name) << QString::fromUtf8(name) << QString::fromLatin1(format);
        };
        for (auto file : {"Rar.rar", "Rar.solid.rar", "Rar5.rar", "Rar5.solid.rar",
                          "Rar.multi.part01.rar", "Rar.multi.solid.part01.rar", "Rar5.multi.part01.rar",
                          "書籍.cbr"})
            row(file, "rar");
        row("image.cab", "cab");
        row("image.tar", "tar");
        row("image.tar.gz", "tgz");
        row("image.tar.bz2", "tbz2");
        row("image.tar.xz", "txz");
        row("pages.cbz", "zip");
        row("pages.cb7", "7z");
        row("pages.7z.001", "001");
        row("nested.tar", "tar");
        row("7Zip.encryptedFiles.7z", "7z");
        row("Rar.encrypted_filesAndHeader.rar", "rar");
        row("Rar5.encrypted_filesAndHeader.rar", "rar");
    }

    void compatibility()
    {
        QFETCH(QString, file);
        QFETCH(QString, format);
        const QDir fixtures(qEnvironmentVariable("QV_TEST_ARCHIVES"));
        if (!qEnvironmentVariableIsSet("QV_TEST_ARCHIVES"))
            QSKIP("Use scripts/test-windows.ps1 for the extended archive corpus");
        const auto path = fixtures.filePath(file);
        QVERIFY(QFile::exists(path));
        QMutex mutex;
        std::unique_ptr<IFileLoader> loader;
        if (format == "rar")
            loader.reset(new FileLoaderRarArchive(nullptr, path));
        else
            loader.reset(new FileLoader7zArchive(nullptr, path, format, true));
        const auto pages = loader->contents();
        if (file.contains(".encrypted")) {
            for (const auto &page : pages)
                QVERIFY(loader->getFile(page, mutex).isEmpty());
            return;
        }
        QEXPECT_FAIL("pages.7z.001", "Legacy reader cannot open split 7z", Abort);
        QVERIFY(loader->isValid());
        if (file == "nested.tar") {
            QCOMPARE(loader->subArchives(), QStringList{"pages.cbz"});
            QVERIFY(pages.isEmpty());
            return;
        }
        if (file.startsWith("pages.")) {
            QCOMPARE(pages.size(), 12);
            const auto first = loader->getFile(pages.first(), mutex);
            QVERIFY(!QImage::fromData(first).isNull());
            QVERIFY(!QImage::fromData(loader->getFile(pages.last(), mutex)).isNull());
            QCOMPARE(loader->getFile(pages.first(), mutex), first);
            return;
        }
        const auto images = pages.filter("test.jpg");
        if (file.startsWith("image.tar."))
            QEXPECT_FAIL("", "Legacy reader lists no images in compressed TAR", Abort);
        QVERIFY(!images.isEmpty());
        const auto page = images.first();
        QVERIFY(page.endsWith("test.jpg"));
        QFile original(fixtures.filePath("test.jpg"));
        QVERIFY(original.open(QIODevice::ReadOnly));
        const auto jpeg = original.readAll();
        const auto bytes = loader->getFile(page, mutex);
        QEXPECT_FAIL("Rar.multi.part01.rar", "Legacy reader returns empty split page", Abort);
        QEXPECT_FAIL("Rar5.multi.part01.rar", "Legacy reader returns empty split page", Abort);
        QCOMPARE(bytes.size(), jpeg.size());
        QCOMPARE(bytes, jpeg);
        const auto decoded = QImage::fromData(bytes);
        QVERIFY(!decoded.isNull());
        QCOMPARE(decoded, QImage::fromData(jpeg));
        QCOMPARE(loader->getFileSize(page), quint64(jpeg.size()));
        QVERIFY(loader->getFileModified(page).isValid());
        if (file.startsWith("image.tar"))
            QCOMPARE(loader->getFileModified(page).toUTC(),
                     QDateTime(QDate(2020, 6, 11), QTime(12, 0), QTimeZone::UTC));
        QVERIFY(loader->getFile("missing.jpg", mutex).isEmpty());
        QCOMPARE(loader->getFile(page, mutex), jpeg);
        if (format == "rar" && !file.contains(".multi."))
            QEXPECT_FAIL("", "Legacy reader exposes a folder named jpg as a page", Abort);
        QCOMPARE(pages.size(), 1);
    }

    void archiveTimes()
    {
        FileLoader7zArchive book(nullptr, DATAPATH "pages.7z", "7z", true);
        QCOMPARE(book.contents().size(), 12);
        QCOMPARE(book.getFileModified("chapter 1/page2.bmp").toUTC(),
                 QDateTime(QDate(2020, 6, 11), QTime(12, 0), QTimeZone::UTC));
    }

    void duplicateEntries()
    {
        // A stored ZIP containing "a.bmp" twice, with payloads "old" and "latest".
        const auto bytes = QByteArray::fromBase64(
            "UEsDBBQAAAAAAABgyVDl1F0/AwAAAAMAAAAFAAAAYS5ibXBvbGRQSwMEFAAAAAAAAGDJUG+RnZMG"
            "AAAABgAAAAUAAABhLmJtcGxhdGVzdFBLAQIUABQAAAAAAABgyVDl1F0/AwAAAAMAAAAFAAAAAAAA"
            "AAAAAAAAAAAAAABhLmJtcFBLAQIUABQAAAAAAABgyVBvkZ2TBgAAAAYAAAAFAAAAAAAAAAAAAAAA"
            "ACYAAABhLmJtcFBLBQYAAAAAAgACAGYAAABPAAAAAAA=");
        QTemporaryDir dir;
        QFile file(dir.filePath("duplicates.zip"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        file.close();
        FileLoader7zArchive archive(nullptr, file.fileName(), "zip");
        QCOMPARE(archive.contents(), QStringList{"a.bmp"});
        QMutex mutex;
        QCOMPARE(archive.getFile("a.bmp", mutex), QByteArray("latest"));
        QCOMPARE(archive.getFileSize("a.bmp"), 6);
    }

    void zip_data();
    void zip();
};

static QString rarSample(const QString &name)
{
    return QStringLiteral(SRCDIR "../Qt7z/Qt7z/p7zip/check/test/") + name + ".rar";
}

void FileLoaderTest::rarEntries()
{
    for (const QString &base : {QString("7za433_rar"), QString("7za433_rar4")}) {
        RarExtractor rar(rarSample(base));
        QVERIFY(rar.open(RarExtractor::OpenModeList, {}));
        const auto files = rar.fileNameList();
        const auto readme = QDir::toNativeSeparators(base + "/readme.txt");
        const auto license = QDir::toNativeSeparators(base + "/doc/copying.txt");
        QVERIFY(files.contains(readme));
        QVERIFY(files.contains(license));
        // Read backwards and repeat. Only the two text files are requested.
        const QByteArray text = rar.fileData(readme);
        QCOMPARE(QCryptographicHash::hash(text, QCryptographicHash::Sha256).toHex(),
                 "2a58488a3410536b69fb93634f05c9be8133b9afbdbd646e07fc55dd1289d4b7");
        QCOMPARE(QCryptographicHash::hash(rar.fileData(license), QCryptographicHash::Sha256).toHex(),
                 "2c3c3ef532828bcd42bb3127349625a25291ff5ae7e6f8d42e0fe9b5be836a99");
        QCOMPARE(rar.fileData(readme), text);
        FileLoaderRarArchive loader(nullptr, rarSample(base));
        QCOMPARE(loader.getFileSize(readme), quint64(text.size()));
        QVERIFY(loader.getFileModified(readme).isValid());
        QCOMPARE(loader.getFileSize("missing.jpg"), 0U);
        QVERIFY(!loader.getFileModified("missing.jpg").isValid());
        QVERIFY(rar.fileData("missing.jpg").isEmpty());
    }
}

#ifdef Q_OS_WIN
void FileLoaderTest::renameOpenRar()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("book.cbr");
    const auto moved = dir.filePath("renamed.cbr");
    QVERIFY(QFile::copy(rarSample("7za433_rar4"), path));
    FileLoaderRarArchive reader(nullptr, path);
    QVERIFY(reader.isValid());
    QVERIFY(MoveFileW(reinterpret_cast<LPCWSTR>(path.utf16()),
                      reinterpret_cast<LPCWSTR>(moved.utf16())));
}
#endif

void FileLoaderTest::closeRar()
{
    QTemporaryDir dir;
    const auto path = dir.filePath(QStringLiteral("アーカイブ.cbr"));
    QVERIFY(QFile::copy(rarSample("7za433_rar4"), path));
    {
        FileLoaderRarArchive reader(nullptr, path);
        QVERIFY(reader.isValid());
        QVERIFY(reader.contents().isEmpty());
    }
#ifdef Q_OS_WIN
    // An exclusive open must succeed even if readers allowed FILE_SHARE_DELETE.
    HANDLE handle = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ, 0,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    QVERIFY(handle != INVALID_HANDLE_VALUE);
    CloseHandle(handle);
#endif
    QVERIFY(QFile::remove(path));
}

void FileLoaderTest::rejectInvalidRar()
{
    QTemporaryDir dir;
    QFile file(dir.filePath("invalid.rar"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write("invalid archive") > 0);
    file.close();

    FileLoaderRarArchive rar(nullptr, file.fileName());
    QVERIFY(!rar.isValid());
    QVERIFY(rar.contents().isEmpty());
    QVERIFY(!rar.isValid());
}

void FileLoaderTest::rejectInvalid7z()
{
    QTemporaryDir dir;
    QFile file(dir.filePath("invalid.7z"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write("invalid archive") > 0);
    file.close();

    FileLoader7zArchive seven(nullptr, file.fileName(), "7z", true);
    QVERIFY(!seven.isValid());
    QVERIFY(seven.contents().isEmpty());
    QVERIFY(!seven.isValid());
}

void FileLoaderTest::solidArchive()
{
    // One solid block with two image entries separated by an unrelated file.
    const auto archive = QByteArray::fromBase64(
        "N3q8ryccAAQP0ePvegAAAAAAAAAgAAAAAAAAAJyZaaQBAB9maXJzdCBpbWFnZXNraXAg"
        "dGhpc3NlY29uZCBpbWFnZQAAAIEzB64P0Es5PJ8/R0EFh4ajPzNXu2jMu4IUXjYHD4v+"
        "sIymz6mpAy2quRFnE2LHPi2o0rqYiL+kUDBpfPhyEkDVaSrSn9MCDn+KQKYRvkdzyzgg"
        "ABcGJAEJVgAHCwEAASMDAQEFXQAQAAAMdgoB+RcSKQAA");
    QTemporaryDir dir;
    QFile file(dir.filePath("solid.7z"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(archive), archive.size());
    file.close();

    FileLoader7zArchive seven(nullptr, file.fileName(), "7z", true);
    QCOMPARE(seven.contents(), QStringList({"a.bmp", "c.bmp"}));
    QMutex mutex;
    QCOMPARE(seven.getFile("c.bmp", mutex), QByteArray("second image"));
    QCOMPARE(seven.getFile("a.bmp", mutex), QByteArray("first image"));
}

void FileLoaderTest::zip_data()
{
    QTest::addColumn<QString>("archive");
    for (const char *name : {"deflate-mbcs", "deflate-utf8", "deflate64-mbcs", "deflate64-utf8"})
        QTest::newRow(name) << QString::fromLatin1(name) + ".zip";
}

void FileLoaderTest::zip()
{
    QFETCH(QString, archive);
    const QString path = DATAPATH + archive;
    QVERIFY2(QFile::exists(path), qPrintable(path));
    FileLoader7zArchive seven(nullptr, path, "zip");
    QCOMPARE(seven.volumePath(), path);

    const QStringList files = seven.contents();
    QCOMPARE(files.size(), 1);
    QString folder = QStringLiteral("サンプルフォルダ");
#ifdef Q_OS_WIN
    // The unmarked entries contain CP932 bytes. 7-Zip decodes these with
    // the host OEM code page. UTF-8 entries must be identical on every host.
    if (archive.endsWith("-mbcs.zip")) {
        const auto bytes = QByteArray::fromHex("835483938376838b83748348838b835f");
        wchar_t decoded[16];
        const int length = MultiByteToWideChar(CP_OEMCP, 0, bytes.constData(),
                                                int(bytes.size()), decoded, 16);
        QVERIFY(length > 0);
        folder = QString::fromWCharArray(decoded, length);
    }
#endif
    QCOMPARE(QDir::fromNativeSeparators(files[0]), folder + "/test.bmp");

    QMutex mutex;
    const QByteArray bytes = seven.getFile(files[0], mutex);
    QCOMPARE(bytes.size(), 1080054);
    QCOMPARE(QImage::fromData(bytes, "bmp").width(), 600);
}

QTEST_GUILESS_MAIN(FileLoaderTest)

#include "tst_fileloadertest.moc"
