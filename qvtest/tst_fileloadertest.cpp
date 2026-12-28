#include <QString>
#include <QtTest>
#include <QCoreApplication>
#include "fileloader7zarchive.h"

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

public:
    FileLoaderTest();

private Q_SLOTS:
    void initTestCase() { QVERIFY(FileLoader7zArchive::initializeLib()); }
    void cleanupTestCase() { FileLoader7zArchive::uninitializeLib(); }
    void solidArchive();
    void testCase1_deflate_mbcs();
    void testCase2_deflate_utf8();
    void testCase3_deflate64_mbcs();
    void testCase4_deflate64_utf8();
};

FileLoaderTest::FileLoaderTest()
{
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

void FileLoaderTest::testCase1_deflate_mbcs()
{
    FileLoader7zArchive seven(nullptr, DATAPATH "deflate-mbcs.zip", "zip");
    Q_ASSERT(seven.volumePath() == DATAPATH "deflate-mbcs.zip");

    // check filelist
    QStringList files = seven.contents();
    QCOMPARE(files.size(), 1);
    Q_ASSERT(QDir::fromNativeSeparators(files[0]) == "サンプルフォルダ/test.bmp");

    QMutex mutex;
    QByteArray bytes = seven.getFile(files[0], mutex);
    QCOMPARE(bytes.size(), 1080054);
    QImage image = QImage::fromData(bytes, "bmp");
    QCOMPARE(image.width(), 600);
}

void FileLoaderTest::testCase2_deflate_utf8()
{
    FileLoader7zArchive seven(nullptr, DATAPATH "deflate-utf8.zip", "zip");
    Q_ASSERT(seven.volumePath() == DATAPATH "deflate-utf8.zip");

    // check filelist
    QStringList files = seven.contents();
    QCOMPARE(files.size(), 1);
    Q_ASSERT(QDir::fromNativeSeparators(files[0]) == "サンプルフォルダ/test.bmp");

    QMutex mutex;
    QByteArray bytes = seven.getFile(files[0], mutex);
    QCOMPARE(bytes.size(), 1080054);
    QImage image = QImage::fromData(bytes, "bmp");
    QCOMPARE(image.width(), 600);
}

void FileLoaderTest::testCase3_deflate64_mbcs()
{
    FileLoader7zArchive seven(nullptr, DATAPATH "deflate64-mbcs.zip", "zip");
    Q_ASSERT(seven.volumePath() == DATAPATH "deflate64-mbcs.zip");

    // check filelist
    QStringList files = seven.contents();
    QCOMPARE(files.size(), 1);
    Q_ASSERT(QDir::fromNativeSeparators(files[0]) == "サンプルフォルダ/test.bmp");

    QMutex mutex;
    QByteArray bytes = seven.getFile(files[0], mutex);
    QCOMPARE(bytes.size(), 1080054);
    QImage image = QImage::fromData(bytes, "bmp");
    QCOMPARE(image.width(), 600);
}

void FileLoaderTest::testCase4_deflate64_utf8()
{
    FileLoader7zArchive seven(nullptr, DATAPATH "deflate64-utf8.zip", "zip");
    Q_ASSERT(seven.volumePath() == DATAPATH "deflate64-utf8.zip");

    // check filelist
    QStringList files = seven.contents();
    QCOMPARE(files.size(), 1);
    Q_ASSERT(QDir::fromNativeSeparators(files[0]) == "サンプルフォルダ/test.bmp");

    QMutex mutex;
    QByteArray bytes = seven.getFile(files[0], mutex);
    QCOMPARE(bytes.size(), 1080054);
    QImage image = QImage::fromData(bytes, "bmp");
    QCOMPARE(image.width(), 600);
}

QTEST_MAIN(FileLoaderTest)

#include "tst_fileloadertest.moc"
