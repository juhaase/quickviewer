#include <QString>
#include <QtTest>
#include <QCoreApplication>
#include <QImageReader>
#include "fileloader7zarchive.h"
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
    void solidArchive();
    void zip_data();
    void zip();
};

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
