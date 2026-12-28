#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QMovie>
#include <QTest>
#include "testruntime.h"

class HeifTest : public QObject
{
    Q_OBJECT

private slots:
    void discovery()
    {
        for (const QByteArray format : {"heic", "heif", "avif"}) {
            QVERIFY(QImageReader::supportedImageFormats().contains(format));
            QVERIFY(QImageReader::imageFormatsForMimeType("image/" + format).contains(format));
        }
    }

    void still_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<QSize>("size");
        QTest::addColumn<bool>("alpha");
        QTest::newRow("primary image") << QString("example.heic") << QSize(1280, 854) << false;
        QTest::newRow("cropped") << QString("clap_cropped.heic") << QSize(64, 64) << false;
        QTest::newRow("12-bit") << QString("RGBA_12__128x128.heif") << QSize(128, 128) << true;
        QTest::newRow("AV1") << QString("example.avif") << QSize(800, 533) << false;
        QTest::newRow("rotated") << QString("abc_color_irot_alpha_irot.avif") << QSize(256, 512) << true;
    }

    void still()
    {
        QFETCH(QString, file);
        QFETCH(QSize, size);
        QFETCH(bool, alpha);
        QFile source(HEIF_SAMPLES + file);
        QVERIFY2(source.open(QIODevice::ReadOnly), "Run scripts/install-libheif.ps1 -WithTestImages");
        const auto bytes = source.readAll();
        QBuffer page;
        page.setData(bytes);
        QVERIFY(page.open(QIODevice::ReadOnly));
        QImageReader reader(&page, file.section('.', -1).toLatin1());
        QVERIFY(reader.canRead());
        QCOMPARE(reader.size(), size);
        QVERIFY(!reader.supportsAnimation());
        QImage image = reader.read();
        checkLoadedModule("imageformats/qheif.dll");
        checkLoadedModule("heif.dll");
        QCOMPARE(image.size(), size);
        QCOMPARE(image.format(), alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
        QVERIFY(!reader.canRead());
        QCOMPARE(QImage(source.fileName()), image);
        QCOMPARE(QImage::fromData(bytes), image);
        if (file == "abc_color_irot_alpha_irot.avif")
            QCOMPARE(qAlpha(image.pixel(0, 0)), 128);
        if (file == "clap_cropped.heic") {
            QVERIFY(qRed(image.pixel(0, 0)) > 240);
            QVERIFY(qBlue(image.pixel(0, 0)) < 30);
        }
    }

    void sequence()
    {
        QVERIFY(QMovie::supportedFormats().contains("avif"));
        QImageReader reader(HEIF_SAMPLES "colors-animated-8bpc-alpha-exif-xmp.avif");
        QVERIFY(reader.supportsAnimation());
        QCOMPARE(reader.loopCount(), -1);
        QCOMPARE(reader.size(), QSize(150, 150));
        for (int i = 0; i < 5; ++i) {
            QVERIFY(reader.canRead());
            const auto frame = reader.read();
            QCOMPARE(frame.size(), QSize(150, 150));
            QCOMPARE(qAlpha(frame.pixel(0, 0)), 128);
            QCOMPARE(reader.currentImageNumber(), i);
            QCOMPARE(reader.nextImageDelay(), 167);
        }
        QVERIFY(!reader.canRead());
        QCOMPARE(reader.imageCount(), 5);
    }

    void sequenceWithoutPrimaryItem()
    {
        QFile source(HEIF_SAMPLES "Chimera-AV1-10bit-480x270.avif");
        QVERIFY(source.open(QIODevice::ReadOnly));
        const auto bytes = source.readAll();
        QBuffer page;
        page.setData(bytes);
        QImageReader reader(&page, "avif");
        QVERIFY(reader.supportsAnimation());
        QCOMPARE(reader.size(), QSize(480, 270));
        QCOMPARE(reader.loopCount(), 0);
        const auto first = reader.read();
        QCOMPARE(first.size(), reader.size());
        QCOMPARE(first, QImage(source.fileName()));
        QCOMPARE(reader.nextImageDelay(), 42);
        for (int i = 1; i < 95; ++i) {
            QVERIFY(reader.canRead());
            QCOMPARE(reader.read().size(), first.size());
        }
        QVERIFY(!reader.canRead());
        QCOMPARE(reader.imageCount(), 95);
        QCOMPARE(page.data(), bytes);
        QVERIFY(source.seek(0));
        QCOMPARE(source.readAll(), bytes);
    }

    void invalidInput()
    {
        QVERIFY(QImage::fromData(QByteArray("not an image"), "heic").isNull());
        QFile source(HEIF_SAMPLES "example.avif");
        QVERIFY(source.open(QIODevice::ReadOnly));
        QVERIFY(QImage::fromData(source.read(100), "avif").isNull());
    }

    void allocationLimit()
    {
        const int oldLimit = QImageReader::allocationLimit();
        QImageReader::setAllocationLimit(1);
        QImage image(HEIF_SAMPLES "example.heic");
        QImageReader::setAllocationLimit(oldLimit);
        QVERIFY(image.isNull());
    }
};

QTEST_GUILESS_MAIN(HeifTest)
#include "tst_heif.moc"
