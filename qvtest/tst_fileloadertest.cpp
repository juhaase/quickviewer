#include "imageformats.h"
#include <QString>
#include <QtTest>
#include <QCoreApplication>
#include <QImageReader>
#include "fileloaderarchive.h"
#include "fileloaderdirectory.h"
#include "testruntime.h"

#define DATAPATH SRCDIR "data/"

/**
 * @brief The FileLoaderTest class
 *
 * ZIP loading check with FileLoaderArchive.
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
        checkLoadedModule("archive.dll");
        checkLoadedModule("unarr.dll");
    }
    void classifyBeforeDiscovery()
    {
        QCOMPARE(ImageFormats::hint("preview.GIF"), QByteArray("gif"));
        QCOMPARE(ImageFormats::hint("preview.JPEG"), QByteArray("jpg"));
        QVERIFY(ImageFormats::hasRawMetadata("preview.TIFF"));
        QVERIFY(ImageFormats::isImage("preview.jfi"));
        QVERIFY(!ImageFormats::isImage("preview.txt"));
        QVERIFY(!ImageFormats::isImage("png"));
        QVERIFY(ImageFormats::hint("notejpg").isEmpty());
        QVERIFY(!ImageFormats::hasRawMetadata("notiff"));
        QVERIFY(ImageFormats::hint("notgif").isEmpty());
        QVERIFY(ImageFormats::isImage("a.b/cover.JFIF"));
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
        const auto current = FileLoaderDirectory::currentVersion(dir.filePath("1.png"));
        QVERIFY(current);
        QCOMPARE(*current, folder.listing().versions.value("1.png"));
        QVERIFY(!FileLoaderDirectory::currentVersion(dir.filePath("sub")));
        const auto snapshot = FileLoaderDirectory::scan(dir.path(), true);
        QCOMPARE(snapshot.images, (QStringList{"1.png", QDir::toNativeSeparators("sub/2.png")}));
        QCOMPARE(snapshot.directories.size(), 3);
        QVERIFY(snapshot.directories.contains(dir.filePath("sub/empty")));
        QVERIFY(QFile::remove(dir.filePath("1.png")));
        QMutex mutex;
        QVERIFY(folder.getFile("1.png", mutex).isEmpty());
        QVERIFY(!FileLoaderDirectory::currentVersion(dir.filePath("1.png")));
        QVERIFY(FileLoaderDirectory::scan(dir.path(), false).images.isEmpty());
        QVERIFY(QFile::remove(dir.filePath("notes.txt")));
        QVERIFY(QFile::remove(dir.filePath("set.cbz")));
        FileLoaderDirectory wrapper(nullptr, dir.path());
        QCOMPARE(wrapper.realVolumePath(), dir.filePath("sub"));
        QCOMPARE(wrapper.contents(), QStringList{"2.png"});
    }

    void replaceOpenImage()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("保存 01.png"));
        QImage first(32, 24, QImage::Format_RGB32);
        first.fill(Qt::red);
        QVERIFY(first.save(path));
        QFile reader(path);
        QVERIFY(FileLoaderDirectory::openImage(reader));
        // Editors can rotate the old file to a backup while a read is in flight.
        const auto backup = directory.filePath("backup");
        QVERIFY(QFile::rename(path, backup));
        QSaveFile save(path);
        QVERIFY(save.open(QIODevice::WriteOnly));
        QImage second(first.size(), first.format());
        second.fill(Qt::blue);
        QVERIFY(second.save(&save, "PNG"));
        QVERIFY2(save.commit(), qPrintable(save.errorString()));
        QCOMPARE(QImage::fromData(reader.readAll()).pixelColor(0, 0), QColor(Qt::red));
        QCOMPARE(QImage::fromData(FileLoaderDirectory::readFile(path)).pixelColor(0, 0), QColor(Qt::blue));
        reader.close();
        QVERIFY(QFile::remove(backup));
        QVERIFY(QFile::remove(path));
        QVERIFY(FileLoaderDirectory::readFile(path).isEmpty());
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
            QCOMPARE(ImageFormats::isImage("preview." + QString::fromLatin1(ext)), enabled);
        }
    }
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
        for (auto file : {"Rar.rar", "Rar.solid.rar", "Rar5.rar", "Rar5.solid.rar",
                          "Rar.multi.part01.rar", "Rar.multi.solid.part01.rar", "Rar5.multi.part01.rar",
                          "書籍.cbr", "image.cab", "image.tar", "image.tar.gz", "image.tar.bz2", "image.tar.xz",
                          "image.ar", "image.cpio", "image.iso", "image.lha", "image.lzh", "image.tar.lzma",
                          "image.tar.Z", "image.tgz", "image.tbz", "image.tbz2", "image.txz", "pages.zip.001",
                          "pages.cbz", "pages.cb7", "pages.7z.001", "nested.tar", "7Zip.encryptedFiles.7z",
                          "Rar.encrypted_filesAndHeader.rar", "Rar5.encrypted_filesAndHeader.rar"})
            QTest::newRow(file) << QString::fromUtf8(file);
    }

    void compatibility()
    {
        QFETCH(QString, file);
        const QDir fixtures(qEnvironmentVariable("QV_TEST_ARCHIVES"));
        if (!qEnvironmentVariableIsSet("QV_TEST_ARCHIVES"))
            QSKIP("Use scripts/test-windows.ps1 for the extended archive corpus");
        const auto path = fixtures.filePath(file);
        QVERIFY(QFile::exists(path));
        QMutex mutex;
        QVERIFY(IFileLoader::isArchiveFile(path));
        FileLoaderArchive loader(nullptr, path, true);
        const auto pages = loader.contents();
        if (file.contains(".encrypted")) {
            for (const auto &page : pages)
                QVERIFY(loader.getFile(page, mutex).isEmpty());
            return;
        }
        QVERIFY(loader.isValid());
        if (file == "nested.tar") {
            QCOMPARE(loader.subArchives(), QStringList{"pages.cbz"});
            QVERIFY(pages.isEmpty());
            return;
        }
        if (file.startsWith("pages.")) {
            QCOMPARE(pages.size(), 12);
            const auto first = loader.getFile(pages.first(), mutex);
            QVERIFY(!QImage::fromData(first).isNull());
            QVERIFY(!QImage::fromData(loader.getFile(pages.last(), mutex)).isNull());
            QCOMPARE(loader.getFile(pages.first(), mutex), first);
            return;
        }
        QCOMPARE(pages.size(), 1);
        const auto page = pages.first();
        QVERIFY(page.endsWith("test.jpg"));
        QFile original(fixtures.filePath("test.jpg"));
        QVERIFY(original.open(QIODevice::ReadOnly));
        const auto jpeg = original.readAll();
        const auto bytes = loader.getFile(page, mutex);
        QCOMPARE(bytes.size(), jpeg.size());
        QCOMPARE(bytes, jpeg);
        const auto decoded = QImage::fromData(bytes);
        QVERIFY(!decoded.isNull());
        QCOMPARE(decoded, QImage::fromData(jpeg));
        QCOMPARE(loader.getFileSize(page), quint64(jpeg.size()));
        QVERIFY(loader.getFileModified(page).isValid());
        if (file.startsWith("image.tar"))
            QCOMPARE(loader.getFileModified(page).toUTC(),
                     QDateTime(QDate(2020, 6, 11), QTime(12, 0), QTimeZone::UTC));
        QVERIFY(loader.getFile("missing.jpg", mutex).isEmpty());
        QCOMPARE(loader.getFile(page, mutex), jpeg);
    }

    void cachePolicy()
    {
        const auto src = QStringLiteral(DATAPATH "pages.7z");
        QTemporaryDir dir;
        const auto path = dir.filePath("book.cb7");
        QVERIFY(QFile::copy(src, path));
        FileLoaderArchive uncached(nullptr, path);
        FileLoaderArchive cached(nullptr, path, true);
        QCOMPARE(uncached.getCacheMode(), IFileLoader::InflateNoCached);
        QCOMPARE(cached.getCacheMode(), IFileLoader::InflateCached);
        auto *temp = cached.findChild<QTemporaryFile *>();
        QVERIFY(temp && QFile::exists(temp->fileName()));
        const auto pages = cached.contents();
        QCOMPARE(pages, uncached.contents());
        QCOMPARE(pages.size(), 12);
        QMutex mutex;
        for (const int index : {11, 0, 7, 1, 8, 3, 11}) {
            const auto bytes = cached.getFile(pages[index], mutex);
            QVERIFY(!bytes.isEmpty());
            QCOMPARE(bytes, uncached.getFile(pages[index], mutex));
        }
        QVERIFY(QFile::remove(path));
        QVERIFY(uncached.getFile(pages.first(), mutex).isEmpty());
        QVERIFY(!cached.getFile(pages.first(), mutex).isEmpty());
    }

    void archiveExtensions()
    {
        for (const auto &ext : IFileLoader::archiveExtensions())
            QVERIFY(IFileLoader::isArchiveFile("Volume.1." + ext.toUpper()));
        QVERIFY(IFileLoader::isArchiveFile("volume.part01.RAR"));
        QVERIFY(!IFileLoader::isArchiveFile("volume.part02.rar"));
        QVERIFY(!IFileLoader::isArchiveFile("volume.7z.002"));
        QVERIFY(!IFileLoader::isArchiveFile("volume.gz"));
        QVERIFY(!IFileLoader::isArchiveFile("volume.zipper"));
    }

    void archiveTimes()
    {
        FileLoaderArchive book(nullptr, DATAPATH "pages.7z", true);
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
        FileLoaderArchive archive(nullptr, file.fileName());
        QCOMPARE(archive.contents(), QStringList{"a.bmp"});
        QMutex mutex;
        QCOMPARE(archive.getFile("a.bmp", mutex), QByteArray("latest"));
        QCOMPARE(archive.getFileSize("a.bmp"), 6);
    }

    void zip_data();
    void zip();
};

static QString rarSample()
{
    return QDir(qEnvironmentVariable("QV_TEST_ARCHIVES")).filePath("Rar.rar");
}

#ifdef Q_OS_WIN
void FileLoaderTest::renameOpenRar()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("book.cbr");
    const auto moved = dir.filePath("renamed.cbr");
    if (!qEnvironmentVariableIsSet("QV_TEST_ARCHIVES"))
        QSKIP("Set QV_TEST_ARCHIVES for RAR tests");
    QVERIFY(QFile::copy(rarSample(), path));
    FileLoaderArchive reader(nullptr, path);
    QVERIFY(reader.isValid());
    QVERIFY(MoveFileW(reinterpret_cast<LPCWSTR>(path.utf16()),
                      reinterpret_cast<LPCWSTR>(moved.utf16())));
}
#endif

void FileLoaderTest::closeRar()
{
    QTemporaryDir dir;
    const auto path = dir.filePath(QStringLiteral("アーカイブ.cbr"));
    if (!qEnvironmentVariableIsSet("QV_TEST_ARCHIVES"))
        QSKIP("Set QV_TEST_ARCHIVES for RAR tests");
    QVERIFY(QFile::copy(rarSample(), path));
    {
        FileLoaderArchive reader(nullptr, path);
        QVERIFY(reader.isValid());
        QCOMPARE(reader.contents().size(), 1);
        QCOMPARE(reader.getFileSize("missing.jpg"), 0U);
        QVERIFY(!reader.getFileModified("missing.jpg").isValid());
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

    FileLoaderArchive rar(nullptr, file.fileName());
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

    FileLoaderArchive seven(nullptr, file.fileName(), true);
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

    FileLoaderArchive seven(nullptr, file.fileName(), true);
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
    FileLoaderArchive seven(nullptr, path);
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
