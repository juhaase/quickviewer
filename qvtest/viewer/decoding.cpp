#include "tst_viewer.h"
#include "ResizeHalf.h"
#include "exif.h"
#include "fileloaderdirectory.h"
#include "optionsdialog.h"
#include "qzimg.h"
#include "pixelrows.h"
#include "printresolution.h"
#include "svgnative/SVGDocument.h"
#include "svgnative/ports/qt/QSVGRenderer.h"
#include <QSvgRenderer>
#include <array>
#include <memory>
#include <vector>

using namespace ViewerFixtures;

void ViewerTest::metadataFields()
{
    // Orientation 6 and a flash with compulsory firing and detected return.
    const auto data = QByteArray::fromHex(
        "45786966000049492a00080000000200120103000100000006000000"
        "69870400010000002600000000000000010009920300010000000f00000000000000");
    easyexif::EXIFInfo info;
    QCOMPARE(info.parseFromEXIFSegment(reinterpret_cast<const uchar *>(data.constData()), data.size()),
             PARSE_EXIF_SUCCESS);
    QCOMPARE(info.Orientation, 6);
    QCOMPARE(int(info.Flash), 1);
    QCOMPARE(info.FlashReturnedLight, 3);
    QCOMPARE(info.FlashMode, 1);
}

static QByteArray printTiff(QDataStream::ByteOrder order, quint16 units, quint32 divisor = 2)
{
    QByteArray bytes = order == QDataStream::LittleEndian ? "II" : "MM";
    QDataStream out(&bytes, QIODevice::Append);
    out.setByteOrder(order);
    out << quint16(42) << quint32(8) << quint16(4);
    const auto tag = [&](quint16 id, quint16 format) { out << id << format << quint32(1); };
    constexpr quint32 data = 8 + 2 + 4 * 12 + 4;
    tag(0x0112, 3);
    out << quint16(6) << quint16(0); // Rotate 90 degrees on read.
    tag(0x011a, 5);
    out << data;
    tag(0x011b, 5);
    out << quint32(data + 8);
    tag(0x0128, 3);
    out << units << quint16(0);
    out << quint32(0) << quint32(600) << divisor << quint32(150) << quint32(1);
    return bytes;
}

void ViewerTest::exifPrintResolution()
{
    using namespace PrintResolution;
    for (auto order : {QDataStream::LittleEndian, QDataStream::BigEndian}) {
        const auto tiff = printTiff(order, 2);
        QCOMPARE(fromTiff(tiff), QSizeF(300, 150));
        QCOMPARE(fromTiff(printTiff(order, 3)), QSizeF(762, 381));
        QVERIFY(fromTiff(printTiff(order, 1)).isEmpty());
        QVERIFY(fromTiff(printTiff(order, 2, 0)).isEmpty());
        for (int length = 0; length < tiff.size(); ++length)
            QVERIFY(fromTiff(QByteArrayView(tiff).first(length)).isEmpty());
    }
}

void ViewerTest::containerPrintResolution()
{
    const auto tiff = printTiff(QDataStream::BigEndian, 2);
    const QImage untagged(1, 1, QImage::Format_RGB32);
    QVERIFY(PrintResolution::fromImage({}, untagged).isEmpty());
    // Unitless pHYs describes proportions only. An eXIf chunk may follow IDAT.
    QByteArray png = QByteArray::fromHex("89504e470d0a1a0a000000097048597300000048000000480000000000"
                                         "00000001494441540000000000");
    QVERIFY(PrintResolution::fromImage(png, untagged).isEmpty());
    QByteArray webp = QByteArray::fromHex("52494646640000005745425056503820010000000000");
    for (auto *bytes : {&png, &webp}) {
        QDataStream out(bytes, QIODevice::Append);
        if (bytes == &png) {
            out << quint32(tiff.size());
            out.writeRawData("eXIf", 4);
        } else {
            out.setByteOrder(QDataStream::LittleEndian);
            out.writeRawData("EXIF", 4);
            out << quint32(tiff.size());
        }
        out.writeRawData(tiff.constData(), tiff.size());
        if (bytes == &png)
            out << quint32(0);
        QCOMPARE(PrintResolution::fromImage(*bytes, untagged), QSizeF(300, 150));
        bytes->chop(1);
        QVERIFY(PrintResolution::fromImage(*bytes, untagged).isEmpty());
    }
}

void ViewerTest::printResolution()
{
    QImage source(600, 150, QImage::Format_RGB32);
    source.fill(Qt::red);
    source.setDotsPerMeterX(11811);
    source.setDotsPerMeterY(5906);
    auto decoder = volumeOptions().decoder;
    decoder.options.dontShrink = false;
    decoder.options.textureLimit = 120;
    for (auto format : {"png", "bmp", "jpg"}) {
        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(source.save(&buffer, format));
        const auto path = QStringLiteral("print.") + format;
        auto bytes = buffer.data();
        const auto image = decoder.decode(path, bytes);
        QCOMPARE(image.originalSize, source.size());
        QCOMPARE(image.pixels.size(), QSize(120, 30));
        if (path.endsWith("jpg")) {
            const auto jfif = bytes.indexOf("JFIF");
            QVERIFY(jfif >= 0);
            bytes.replace(jfif + 7, 5, QByteArray::fromHex("0100480048"));
            QCOMPARE(decoder.decode(path, bytes).printDpi, QSizeF(72, 72));
            bytes[jfif + 7] = 2;
            QCOMPARE(decoder.decode(path, bytes).printDpi, QSizeF(182.88, 182.88));
            bytes[jfif + 7] = 0;
            QVERIFY(decoder.decode(path, bytes).printDpi.isEmpty());

            // Explicit EXIF overrides JFIF. Auto-orientation swaps the original
            // dimensions and their densities together, before decoder reduction.
            bytes[jfif + 7] = 1;
            const auto exif = QByteArray("Exif\0\0", 6) + printTiff(QDataStream::LittleEndian, 2);
            QByteArray header;
            QDataStream stream(&header, QIODevice::WriteOnly);
            stream << quint16(0xffe1) << quint16(exif.size() + 2);
            bytes.insert(2, header + exif);
            const auto rotated = decoder.decode(path, bytes);
            QCOMPARE(rotated.exif().Orientation, 6);
            QCOMPARE(rotated.originalSize, QSize(150, 600));
            QCOMPARE(rotated.printDpi, QSizeF(150, 300));
            QCOMPARE(rotated.pixels.size(), QSize(30, 120));
        } else {
            QCOMPARE(image.printDpi, QSizeF(11811 * 0.0254, 5906 * 0.0254));
        }
    }
}

void ViewerTest::nativeSvg()
{
    QFile file("fixtures/formats/vector.svg");
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto data = file.readAll();
    const auto renderer = std::make_shared<SVGNative::QSVGRenderer>();
    const auto document = SVGNative::SVGDocument::CreateSVGDocument(data.constData(), renderer);
    QVERIFY(document);
    QImage canvas(64, 32, QImage::Format_ARGB32);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    renderer->SetPainter(&painter);
    document->Render();
    painter.end();
    QCOMPARE(canvas.pixelColor(32, 16), QColor(Qt::red));
}

void ViewerTest::resizing()
{
    QJsonObject hashes;
    for (auto format : {QImage::Format_RGB32, QImage::Format_ARGB32}) {
        QImage source(128, 64, format);
        source.fill(QColor(192, 96, 48, 128));
        QPainter painter(&source);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(61, 0, 67, 64, QColor(32, 32, 144, 128));
        painter.end();
        const auto check = [&](const QString &key, const QImage &image) {
            QCOMPARE(image.size(), QSize(64, 32));
            const auto pixel = image.pixelColor(10, 10);
            QVERIFY(qAbs(pixel.red() - 192) <= 1);
            QVERIFY(qAbs(pixel.green() - 96) <= 1);
            QVERIFY(qAbs(pixel.blue() - 48) <= 1);
            QCOMPARE(pixel.alpha(), source.pixelColor(20, 20).alpha());
            if (key == QString::number(QZimg::ResizeBicubic)) {
                // Overshoot at the edge distinguishes the historical bicubic kernel.
                QVERIFY(qAbs(image.pixelColor(29, 10).red() - 195) <= 1);
            }
            const auto bytes = image.convertToFormat(QImage::Format_RGBA8888);
            const QByteArrayView data(reinterpret_cast<const char *>(bytes.constBits()), bytes.sizeInBytes());
            hashes[QString::number(format) + "/" + key] =
                QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
        };
        QImage half(64, 32, format);
        ResizeHalf resizer(ResizeHalf::RGBA8888);
        resizer.resizeHV(half.bits(), source.constBits(), source.width(), source.height(),
                         half.bytesPerLine(), source.bytesPerLine());
        check("half", half);
        for (auto filter : {QZimg::ResizeBicubic, QZimg::ResizeSpline16, QZimg::ResizeSpline36,
                            QZimg::ResizeLanczos3, QZimg::ResizeMks2021, QZimg::ResizeEwaLanczosSharp,
                            QZimg::ResizeEwaRobidouxSharp, QZimg::ResizeEwaMitchell, QZimg::ResizeArea})
            check(QString::number(filter), QZimg::scaled(source, half.size(), Qt::IgnoreAspectRatio, filter));
    }
    measurements["resizing"] = hashes;
}

void ViewerTest::resizingAlpha()
{
    // White must stay white even when the resampled alpha rounds down.
    QImage source(73, 35, QImage::Format_ARGB32);
    for (int y = 0; y < source.height(); ++y)
        for (int x = 0; x < source.width(); ++x)
            source.setPixel(x, y, qRgba(255, 255, 255, 64 + (x + 3 * y) % 32));

    for (auto filter : {QZimg::ResizeBicubic, QZimg::ResizeSpline16, QZimg::ResizeSpline36,
                        QZimg::ResizeLanczos3, QZimg::ResizeMks2021, QZimg::ResizeEwaLanczosSharp,
                        QZimg::ResizeEwaRobidouxSharp, QZimg::ResizeEwaMitchell, QZimg::ResizeArea}) {
        const auto image = QZimg::scaled(source, {31, 19}, Qt::IgnoreAspectRatio, filter);
        QCOMPARE(image.size(), QSize(31, 19));
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const auto pixel = image.pixel(x, y);
                QVERIFY(qAlpha(pixel) >= 48 && qAlpha(pixel) <= 112);
                QVERIFY(qRed(pixel) >= 245 && qGreen(pixel) >= 245 && qBlue(pixel) >= 245);
            }
        }
    }
}

void ViewerTest::packedPixelRows()
{
    const auto &ops = QZimg::pixelRows();
    // Offset every plane and include the short rows on either side of a
    // vector boundary. Every byte outside the requested slice must survive.
    constexpr int width = 100;
    std::array<uint32_t, width> image{};
    for (unsigned i = 0; i < width; ++i)
        image[i] = qRgba(i * 19 & 255, i * 7 & 255, 255 - i, i * 31 & 255);
    for (const auto count : {0u, 1u, 7u, 8u, 9u, 31u, 32u, 33u, 63u, 64u, 97u}) {
        std::array<uint8_t, width> r{}, g{}, b{}, alpha{};
        std::array<uint16_t, width> pr{}, pg{}, pb{};
        std::array<uint32_t, width> result{}, expected{};
        const auto *pixels = image.data() + 1;
        ops.unpack(pixels, {r.data() + 1, g.data() + 1, b.data() + 1}, count);
        ops.pack(result.data() + 1, {r.data() + 1, g.data() + 1, b.data() + 1}, count);
        ops.unpackAlpha(pixels, {pr.data() + 1, pg.data() + 1, pb.data() + 1}, alpha.data() + 1, count);
        for (unsigned i = 0; i < width; ++i) {
            const bool inside = i >= 1 && i <= count;
            const auto argb = inside ? image[i] : 0u;
            QCOMPARE(r[i], qRed(argb));
            QCOMPARE(g[i], qGreen(argb));
            QCOMPARE(b[i], qBlue(argb));
            QCOMPARE(result[i], inside ? (argb | 0xff000000u) : 0u);
            QCOMPARE(alpha[i], qAlpha(argb));
            const auto premultiply = [&](unsigned c) { return c * alpha[i] * 65535u / 65025u; };
            QCOMPARE(pr[i], premultiply(qRed(argb)));
            QCOMPARE(pg[i], premultiply(qGreen(argb)));
            QCOMPARE(pb[i], premultiply(qBlue(argb)));
        }
        result.fill(0);
        const QZimg::Planes<const uint16_t> colors{pr.data() + 1, pg.data() + 1, pb.data() + 1};
        QZimg::portableRows.packAlpha(expected.data() + 1, colors, alpha.data() + 1, count);
        ops.packAlpha(result.data() + 1, colors, alpha.data() + 1, count);
        QVERIFY(result == expected);
    }
    if (!functionalOnly)
        return;

    // Check every packed channel/alpha pair and every possible filtered
    // 16-bit channel/alpha pair. Include over-range colors and zero alpha.
    constexpr unsigned codes = 1u << 16;
    std::vector<uint32_t> input(codes), output(codes);
    std::vector<uint16_t> red(codes), green(codes), blue(codes);
    std::vector<uint8_t> alpha(codes);
    for (unsigned i = 0; i < codes; ++i)
        input[i] = qRgba(i & 255, i & 255, i & 255, i >> 8);
    ops.unpackAlpha(input.data(), {red.data(), green.data(), blue.data()}, alpha.data(), codes);
    for (unsigned i = 0; i < codes; ++i) {
        const auto expected = (i & 255) * (i >> 8) * 65535u / 65025u;
        if (red[i] != expected || green[i] != expected || blue[i] != expected || alpha[i] != (i >> 8))
            QFAIL("Incorrect premultiplication");
        red[i] = uint16_t(i);
        green[i] = uint16_t(~i);
        blue[i] = uint16_t(i * 17);
    }
    const QZimg::Planes<const uint16_t> colors{red.data(), green.data(), blue.data()};
    for (unsigned a = 0; a <= 255; ++a) {
        alpha.assign(codes, uint8_t(a));
        ops.packAlpha(output.data(), colors, alpha.data(), codes);
        const auto channel = [a](unsigned value) { return qMin(255u, value * 255 / (257 * qMax(1u, a))); };
        for (unsigned i = 0; i < codes; ++i) {
            if (output[i] != qRgba(channel(red[i]), channel(green[i]), channel(blue[i]), a))
                QFAIL(qPrintable(QString("Alpha %1, color index %2").arg(a).arg(i)));
        }
    }
}

void ViewerTest::independentPageDecoding()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage source(320, 160, QImage::Format_RGB32);
    source.fill(Qt::cyan);
    QVERIFY(source.save(directory.filePath("page.png")));

    ViewerProfile profile;
    profile.decode.textureLimit = 64;
    profile.decode.dontShrink = false;
    BookProgressManager progress(nullptr, directory.filePath("progress.ini"));
    PageManager pages(nullptr, profile, progress);
    QVERIFY(pages.loadVolume(directory.path()));
    const auto size = [&] { return pages.currentPageContent().first().pixels.size(); };
    QCOMPARE(size(), QSize(64, 32));
    const auto key = pages.currentPageContent().first().pixels.cacheKey();
    profile.shader.effect = qvEnums::NearestNeighbor;
    pages.reloadCurrentPage();
    QCOMPARE(pages.currentPageContent().first().pixels.cacheKey(), key);
    profile.decode.dontShrink = true;
    pages.reloadCurrentPage();
    QCOMPARE(size(), source.size());
}

void ViewerTest::decoderSettingsInvalidatePixels()
{
    const int limit = qApp->profile().decode.textureLimit;
    const bool original = qApp->profile().decode.dontShrink;
    const auto restore = qScopeGuard([&] {
        qApp->profile().decode.textureLimit = limit;
        qApp->profile().decode.dontShrink = original;
    });
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage source(320, 160, QImage::Format_RGB32);
    source.fill(Qt::cyan);
    QVERIFY(source.save(directory.filePath("page.png")));
    qApp->profile().decode.textureLimit = 64;
    qApp->profile().decode.dontShrink = false;
    VolumeManager volume(std::make_unique<FileLoaderDirectory>(nullptr, directory.path()), volumeOptions());
    volume.enumerate();
    const auto reduced = volume.getIndexedImageContent(0);
    QCOMPARE(reduced.pixels.size(), QSize(64, 32));
    QCOMPARE(volume.getIndexedImageContent(0).pixels.cacheKey(), reduced.pixels.cacheKey());
    qApp->profile().decode.dontShrink = true;
    // Changing UI state cannot mutate the snapshot held by a job.
    QCOMPARE(volume.getIndexedImageContent(0).pixels.cacheKey(), reduced.pixels.cacheKey());
    volume.setRendering(qApp->profile().decode, qApp->profile().shader);
    QCOMPARE(volume.getIndexedImageContent(0).pixels.size(), source.size());
}

void ViewerTest::readerFallback()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage original(24, 16, QImage::Format_RGB32);
    original.fill(Qt::cyan);
    QVERIFY(original.save(directory.filePath("renamed.jpg"), "PNG"));
    VolumeManager volume(std::make_unique<FileLoaderDirectory>(nullptr, directory.path()), volumeOptions());
    const auto result = volume.readImage("renamed.jpg");
    QCOMPARE(result.pixels, original);
}

void ViewerTest::truncatedJpeg()
{
    VolumeManager volume(std::make_unique<FileLoaderDirectory>(nullptr, root() + "/fixtures"), volumeOptions());
    QElapsedTimer clock;
    clock.start();
    const auto result = volume.readImage("incomplete.jpg");
    QVERIFY(result.fileBytes > 0);
    QVERIFY(result.pixels.isNull());
    // The former 100 retries slept for at least 3.96 seconds.
    QVERIFY2(clock.elapsed() < 3000, "Invalid buffered image delayed the loader");
}

void ViewerTest::svgOptions()
{
    const auto initial = qApp->profile().decode.svg;
    auto restore = qScopeGuard([&] { qApp->profile().decode.setSvg(initial); });
    // Qt supports text. SVG Native targets the restricted icon subset.
    const QByteArray svg =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"128\" height=\"32\" viewBox=\"0 0 128 32\">"
        "<rect width=\"32\" height=\"32\" fill=\"red\"/>"
        "<text x=\"48\" y=\"24\" font-size=\"20\" fill=\"blue\">Qt</text></svg>";
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(writeBytes(directory.filePath("selection.svg"), svg));
    VolumeManager volume(std::make_unique<FileLoaderDirectory>(nullptr, directory.path()), volumeOptions());
    OptionsDialog options(window);
    auto *choice = options.findChild<QComboBox *>("comboBoxHowToLoadSVG");
    QVERIFY(choice);
    for (const QString &method : {QString("imageformat"), QString("qtsvg"), QString("svg-native-loader")}) {
        choice->setCurrentText(method);
        options.reflectResults();
        QCOMPARE(qApp->profile().decode.svg, method);
        volume.setRendering(qApp->profile().decode, qApp->profile().shader);
        const auto image = volume.readImage("selection.svg").pixels;
        QVERIFY(!image.isNull());
        QCOMPARE(image.pixelColor(image.width() / 8, image.height() / 2), QColor(Qt::red));
        if (method == "qtsvg") {
            QImage expected(image.size(), QImage::Format_ARGB32);
            expected.fill(Qt::transparent);
            QPainter painter(&expected);
            QSvgRenderer renderer(svg);
            renderer.render(&painter);
            painter.end();
            QCOMPARE(image, expected);
        }
        QCOMPARE(image.pixelColor(image.width() - 1, image.height() - 1).alpha(), 0);
    }
    qApp->profile().decode.setSvg("qsvg");
    QCOMPARE(qApp->profile().decode.svg, QString("qtsvg"));
}

void ViewerTest::bitmapAndIconFormats()
{
    QImage tile(16, 16, QImage::Format_RGB32);
    tile.fill(Qt::white);
    tile.setPixelColor(2, 2, Qt::black);
    const QString base = "fixtures/tile.";
    for (const auto &ext : {"pbm", "pgm", "ppm", "wbmp", "xbm", "xpm", "ico"}) {
        const auto path = base + ext;
        QVERIFY2(tile.save(path), qPrintable(path));
        const QImage read(path);
        QCOMPARE(read.size(), tile.size());
        QCOMPARE(read.pixelColor(2, 2), QColor(Qt::black));
        QCOMPARE(read.pixelColor(10, 10), QColor(Qt::white));
    }

    // A cursor has the same bitmap as an icon, with hotspot coordinates.
    QFile icon(base + "ico");
    QVERIFY(icon.open(QIODevice::ReadOnly));
    auto cursor = icon.readAll();
    QVERIFY(cursor.size() >= 22);
    cursor[2] = 2;
    cursor.replace(10, 4, QByteArray(4, 0));
    QVERIFY(writeBytes(base + "cur", cursor));
    QCOMPARE(QImage(base + "cur").size(), tile.size());

    // A single 16px PNG representation in an Apple icon container.
    QBuffer png;
    QVERIFY(png.open(QIODevice::WriteOnly));
    QVERIFY(tile.save(&png, "png"));
    QByteArray icns;
    QDataStream out(&icns, QIODevice::WriteOnly);
    out.writeRawData("icns", 4);
    out << quint32(png.size() + 16);
    out.writeRawData("icp4", 4);
    out << quint32(png.size() + 8);
    QVERIFY(writeBytes(base + "icns", icns + png.data()));
    QCOMPARE(QImage(base + "icns").size(), tile.size());

    // Two uncompressed BGRA pixels and a TGA 2.0 footer.
    const auto tga = QByteArray::fromHex("000002000000000000000000020001002028"
                                         "0000ffff00ff00ff0000000000000000")
                     + "TRUEVISION-XFILE." + char(0);
    QVERIFY(writeBytes(base + "tga", tga));
    const QImage pixels(base + "tga");
    QCOMPARE(pixels.size(), QSize(2, 1));
    QCOMPARE(pixels.pixelColor(0, 0), QColor(Qt::red));
    QCOMPARE(pixels.pixelColor(1, 0), QColor(Qt::green));

    // Gzip of an SVG with one white 8x8 rectangle.
    const auto svgz = QByteArray::fromBase64(
        "H4sIAAAAAAAACm3MTQqAIBBA4avIHMCR2kSolymbEewHHZyOH+7bPfjg+dbJvGe5WgAWeVZEVbU6"
        "27sSTs45bJ3AaN6FAyxgOGViGRl9TZv8kjlyKQGUsyTA6MckftKAb4xsAAAA");
    QVERIFY(writeBytes(base + "svgz", svgz));
    QCOMPARE(QImage(base + "svgz").size(), QSize(8, 8));
}

void ViewerTest::mismatchedExtension_data()
{
    QTest::addColumn<QString>("format");
    for (auto format : {"png", "tiff", "webp", "gif", "unknown"})
        QTest::newRow(format) << QString::fromLatin1(format);
}

void ViewerTest::mismatchedExtension()
{
    QFETCH(QString, format);
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    QDir dir(liveFolders.filePath("as-jpg-" + format));
    QVERIFY(dir.mkpath("."));
    const auto first = dir.filePath("1.jpg");
    if (format == "unknown")
        QVERIFY(writeBytes(first, "unsupported video"));
    else if (format == "gif")
        QVERIFY(QFile::copy("fixtures/animation/cycle.gif", first));
    else
        QVERIFY(QFile::copy(QString("fixtures/formats/絵-%1.%1").arg(format), first));
    QVERIFY(QFile::copy(page(2), dir.filePath("2.png")));
    QVERIFY(pages->loadVolume(dir.path()));
    auto &content = pages->currentPageContent().first();
    if (format == "unknown") {
        QVERIFY(content.pixels.isNull());
    } else if (format == "gif") {
        QVERIFY(!content.animation.isNull());
        QCOMPARE(content.pixels.size(), QSize(2, 2));
        QTRY_VERIFY(content.animation.data()->currentFrameNumber() == 1);
    } else {
        QCOMPARE(content.pixels.size(), QSize(320, 480));
        const auto pixel = content.pixels.pixelColor(10, 10);
        QVERIFY(qAbs(pixel.red() - 48) <= 3);
    }
    QVERIFY(pages->nextPage());
    QTRY_COMPARE(center(), pageColor(2));
}

void ViewerTest::cameraFields()
{
    const auto data = taggedJpeg(1);
    easyexif::EXIFInfo info;
    QCOMPARE(info.parseFrom(reinterpret_cast<const uchar *>(data.constData()), data.size()), PARSE_EXIF_SUCCESS);
    QCOMPARE(info.BitsPerSample, 8);
    QCOMPARE(info.SubjectDistance, 2.5);
    QCOMPARE(info.FocalLengthIn35mm, 50);
    QCOMPARE(info.ShutterSpeedValue, 7.0);
    QCOMPARE(info.ExposureBiasValue, -1.0 / 3);
}

void ViewerTest::cameraOrientation_data()
{
    QTest::addColumn<int>("orientation");
    QTest::addColumn<QByteArray>("order");
    int tag = 0;
    for (auto order : {"0123", "1032", "3210", "2301", "0213", "2031", "3120", "1302"})
        QTest::newRow(order) << ++tag << QByteArray(order);
}

void ViewerTest::cameraOrientation()
{
    QFETCH(int, orientation);
    QFETCH(QByteArray, order);
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    QDir dir(liveFolders.filePath(QString("orientation-%1").arg(orientation)));
    QVERIFY(dir.mkpath("."));
    QVERIFY(writeBytes(dir.filePath("camera.jpg"), taggedJpeg(orientation)));
    QVERIFY(pages->loadVolume(dir.path()));
    const auto &metadata = pages->currentPageContent().first().exif();
    QCOMPARE(metadata.Orientation, orientation);
    QVERIFY(!view->pages().empty());
    QCOMPARE(&view->pages().front().image().exif(), &metadata);
    QCoreApplication::processEvents();
    const auto items = view->scene()->items();
    QVERIFY(!items.isEmpty());
    const QRect rect = view->mapFromScene(items.last()->sceneBoundingRect()).boundingRect();
    QCOMPARE(rect.width() < rect.height(), orientation >= 5);
    const auto painted = view->viewport()->grab().toImage();
    const QColor colors[] = {Qt::red, Qt::green, Qt::blue, Qt::yellow};
    for (int i = 0; i < 4; ++i) {
        const QPoint point = rect.topLeft() + QPoint((1 + 2 * (i % 2)) * rect.width() / 4,
                                                     (1 + 2 * (i / 2)) * rect.height() / 4);
        QVERIFY(painted.rect().contains(point));
        const auto pixel = painted.pixelColor(point);
        const auto expected = colors[order.at(i) - '0'];
        QVERIFY2(qAbs(pixel.red() - expected.red()) < 8 && qAbs(pixel.green() - expected.green()) < 8
                 && qAbs(pixel.blue() - expected.blue()) < 8, qPrintable(pixel.name()));
    }
}

void ViewerTest::jpegMetadataAfterOtherAppData()
{
    auto bytes = taggedJpeg(3, false);
    // APP1 is also used for other data such as XMP.
    bytes.insert(2, QByteArray::fromHex("ffe10006696e666f"));
    const auto image = volumeOptions().decoder.decode("photo.jpg", bytes);
    QVERIFY(!image.pixels.isNull());
    const auto copy = image;
    const auto &info = copy.exif();
    QCOMPARE(info.Orientation, 3);
    QCOMPARE(info.ImageWidth, 96u);
    QCOMPARE(info.ImageHeight, 64u);
    QCOMPARE(&image.exif(), &info);
}

void ViewerTest::exifWithoutDimensions()
{
    auto *pages = window->findChild<PageManager *>();
    QVERIFY(pages);
    QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
    QVERIFY(dir.mkpath("."));
    QVERIFY(writeBytes(dir.filePath("photo.jfif"), taggedJpeg(3, false)));
    QVERIFY(pages->loadVolume(dir.path()));
    auto *open = action("actionOpenExif");
    open->trigger();
    QPointer<QWidget> panel = window->findChild<QWidget *>("ExifDialog");
    QVERIFY(panel);
    const auto close = qScopeGuard([&] { if (panel) panel->close(); });
    const auto &info = pages->currentPageContent().first().exif();
    QCOMPARE(info.ImageWidth, 96u);
    QCOMPARE(info.ImageHeight, 64u);
    QCOMPARE(info.Orientation, 3);
}
