#include <QBuffer>
#include <QImageReader>
#include <QMovie>
#include <QTemporaryFile>
#include <QTest>
#include "testruntime.h"

class JpegXLTest : public QObject
{
    Q_OBJECT

    // Tiny lossless fixtures encoded with cjxl 0.13. No encoder needed at test time.
    const QByteArray rgb = QByteArray::fromBase64("/woAcBBQXAgIAAEAVABLGIsVwglsnILvAiEAKPnNTSX4rAA=");
    const QByteArray rgba = QByteArray::fromBase64(
        "AAAADEpYTCANCocKAAAAFGZ0eXBqeGwgAAAAAGp4bCAAAAAtanhsY/8KAHCwoLgQCAAQAFwASxiLFcIJY5yH7wIiABT5zaYIPuuBcAU=");

private slots:
    void discovery()
    {
        QVERIFY(QImageReader::imageFormatsForMimeType("image/jxl").contains("jxl"));
        QVERIFY(QImageReader::supportedImageFormats().contains("jxl"));
        QCOMPARE(QImage::fromData(rgb).pixel(0, 0), qRgb(250, 80, 30));
        QCOMPARE(QImage::fromData(rgba).pixel(1, 0), qRgba(1, 50, 203, 66));
        checkLoadedModule("imageformats/qjxl.dll");
        checkLoadedModule("jxl.dll");
        checkLoadedModule("jxl_cms.dll");
    }

    void pageReader()
    {
        // The viewer reads pages from QBuffer, including images extracted from archives.
        QBuffer buffer;
        buffer.setData(rgb);
        QVERIFY(buffer.open(QIODevice::ReadOnly));
        QImageReader reader(&buffer, "jxl");
        QVERIFY(reader.canRead());
        QCOMPARE(reader.size(), QSize(2, 1));
        QVERIFY(!reader.supportsAnimation());
        QCOMPARE(reader.imageCount(), 1);
        QImage image = reader.read();
        QCOMPARE(image.format(), QImage::Format_RGB32);
        QCOMPARE(image.pixel(1, 0), qRgb(1, 50, 203));
        QVERIFY(!reader.canRead());
        QCOMPARE(reader.size(), image.size());
        QVERIFY(!reader.supportsAnimation());
    }

    void fileHeader()
    {
        QTemporaryFile file;
        QVERIFY(file.open());
        // A container with a large, unrelated box after the image.
        file.write(rgba);
        file.write(QByteArray::fromHex("0004000866726565"));
        file.write(QByteArray(256 * 1024, 0));
        QVERIFY(file.seek(0));
        QImageReader reader(&file);
        QCOMPARE(reader.size(), QSize(2, 1));
        QVERIFY(file.pos() < file.size());
        QCOMPARE(reader.read().pixel(1, 0), qRgba(1, 50, 203, 66));
    }

    void compressedPrintResolution()
    {
        // A Brotli-compressed Exif box between two parts of the codestream.
        // The primary TIFF directory specifies 1200 pixels per inch on both axes.
        const auto exif = QByteArray::fromHex(
            "0000004062726f62457869661b45000084206ff79e4dc88462a228742175e090"
            "4338983ee1b6c0a05e1c2b75c07b36ba8ca14d01ca890937964ca1f5b7533f02");
        const auto bytes = rgba.left(32) + QByteArray::fromHex("000000176a786c7000000000")
                         + rgb.left(11) + exif + QByteArray::fromHex("000000246a786c7080000001")
                         + rgb.mid(11);
        const auto image = QImage::fromData(bytes);
        QCOMPARE(image.size(), QSize(2, 1));
        QCOMPARE(image.pixel(1, 0), qRgb(1, 50, 203));
        QCOMPARE(image.dotsPerMeterX(), 47244);
        QCOMPARE(image.dotsPerMeterY(), 47244);
    }

    void trailingPrintResolution()
    {
        // The TIFF header follows a six-byte prefix. Densities are in pixels/cm.
        auto exif = QByteArray::fromHex(
            "0000005445786966000000064578696600004d4d002a000000080003"
            "011a00050000000100000032011b0005000000010000003a012800030000000100030000"
            "000000000000012c000000010000009600000001");
        const auto image = QImage::fromData(rgba + exif);
        QCOMPARE(image.dotsPerMeterX(), 30000);
        QCOMPARE(image.dotsPerMeterY(), 15000);

        exif[8] = char(0xff); // Offset past the end of the box.
        const auto invalid = QImage::fromData(rgba + exif);
        const auto untagged = QImage::fromData(rgba);
        QCOMPARE(invalid, untagged);
        QCOMPARE(invalid.dotsPerMeterX(), untagged.dotsPerMeterX());
        QCOMPARE(invalid.dotsPerMeterY(), untagged.dotsPerMeterY());
    }

    void grayscale()
    {
        const auto gray = QByteArray::fromBase64("/woAcBAUFwIIAAEAKABLGIsVwkldDiAF");
        const QImage image = QImage::fromData(gray);
        QCOMPARE(image.pixel(0, 0), qRgb(32, 32, 32));
        QCOMPARE(image.pixel(1, 0), qRgb(170, 170, 170));
        const auto grayAlpha = QByteArray::fromBase64("/woAcLAoLgQIABAASABLGIsVwkmDXLrAAQABYIB+hkI=");
        QCOMPARE(QImage::fromData(grayAlpha).pixel(0, 0), qRgba(128, 128, 128, 128));
    }

    void sixteenBitInput()
    {
        const auto deep = QByteArray::fromBase64(
            "AAAADEpYTCANCocKAAAAFGZ0eXBqeGwgAAAAAGp4bCAAAAAJanhsbAoAAAAzanhsY/8KAHD8ABQX"
            "AggAAQBwAEsYixVCCtg4DRi+C4QAUAHKz++mdqpKNcIvawM=");
        QCOMPARE(QImage::fromData(deep), QImage::fromData(rgb));
    }

    void animation()
    {
        QVERIFY(QMovie::supportedFormats().contains("jxl"));
        QBuffer buffer;
        buffer.setData(QByteArray::fromBase64("/woAEEEAAopLAggAIgAAKABLGIsVwklBTn8ACAAyBAAoAEsYixXCSUEO/QE="));
        QVERIFY(buffer.open(QIODevice::ReadOnly));
        QImageReader reader(&buffer);
        QVERIFY(reader.supportsAnimation());
        QCOMPARE(reader.loopCount(), -1);
        QCOMPARE(reader.read().pixel(0, 0), qRgb(255, 0, 0));
        QCOMPARE(reader.nextImageDelay(), 80);
        QCOMPARE(reader.read().pixel(0, 0), qRgb(0, 0, 255));
        QCOMPARE(reader.nextImageDelay(), 120);
        QVERIFY(!reader.canRead());
        QCOMPARE(reader.imageCount(), 2);
    }

    void invalidInput()
    {
        QVERIFY(QImage::fromData(QByteArray("not an image"), "jxl").isNull());
        QVERIFY(QImage::fromData(rgb.chopped(6), "jxl").isNull());
        QVERIFY(QImage::fromData(rgba.left(22), "jxl").isNull());
        // Corrupt optional metadata should not prevent reading the pixels.
        auto bytes = rgba;
        bytes.insert(32, QByteArray::fromHex("0000000e62726f6245786966ffff"));
        QCOMPARE(QImage::fromData(bytes), QImage::fromData(rgba));
    }

    void allocationLimit()
    {
        const auto solid = QByteArray::fromBase64(
            "/wq6EgFBcSEIAgEAHAAAAMABHMABHMABHMABHMABiSRRLFhIAiJJFAsWkgAiSRQLFpIAIkkUCxaSACJJ"
            "FAsWkgAiSRQLFpIAIkkUCxaSACJJFAsWkgAiSRQLFpIAIkkUCxaSAA==");
        QCOMPARE(QImage::fromData(solid).size(), QSize(600, 600));
        const int oldLimit = QImageReader::allocationLimit();
        QImageReader::setAllocationLimit(1);
        const auto result = QImage::fromData(solid);
        QImageReader::setAllocationLimit(oldLimit);
        QVERIFY(result.isNull());
    }
};

QTEST_GUILESS_MAIN(JpegXLTest)
#include "tst_jpegxl.moc"
