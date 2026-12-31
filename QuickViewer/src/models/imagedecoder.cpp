#include "imagedecoder.h"
#include "printresolution.h"
#include "fileloaderdirectory.h"
#include "viewertrace.h"

#include <QSvgRenderer>
#include "imageformats.h"
#include <QtEndian>
#include "qzimg.h"
#include "svgnative/SVGDocument.h"
#include "svgnative/ports/qt/QSVGRenderer.h"

using namespace SVGNative;

// Reuse the APP marker walk for print density. Defer the full camera data as before.
static ImageContent::Metadata jpegMetadata(QByteArrayView header, QSize original, QSizeF &printDpi)
{
    ImageContent::Metadata metadata;
    while (header.size() >= 4 && uchar(header.front()) == 0xff) {
        header.slice(1);
        const auto marker = uchar(header.front());
        if (marker == 0xff)
            continue; // Padding between markers.
        if (marker == 0xda || marker == 0xd9)
            break;
        if (marker == 0x01 || (marker >= 0xd0 && marker <= 0xd7)) {
            header.slice(1);
            continue;
        }
        const auto length = qFromBigEndian<quint16>(header.data() + 1);
        if (length < 2 || length > header.size() - 1)
            break;
        const auto payload = header.sliced(3, length - 2);
        if (marker == 0xe0 && printDpi.isEmpty()) {
            printDpi = PrintResolution::fromJfif(payload);
        } else if (marker == 0xe1 && !metadata.valid() && length >= 16
                   && payload.startsWith(QByteArrayView("Exif\0\0", 6))) {
            // Prefer a physical EXIF resolution over a generic JFIF density.
            if (const auto dpi = PrintResolution::fromTiff(payload.sliced(6)); !dpi.isEmpty())
                printDpi = dpi;
            // No thread or full JPEG retained. Parse once, on first use across all page copies.
            metadata = std::async(std::launch::deferred, [data = payload.toByteArray(), original] {
                easyexif::EXIFInfo info;
                if (info.parseFromEXIFSegment(reinterpret_cast<const uchar *>(data.constData()),
                                              unsigned(data.size())) == PARSE_EXIF_SUCCESS) {
                    if (!info.ImageWidth)
                        info.ImageWidth = original.width();
                    if (!info.ImageHeight)
                        info.ImageHeight = original.height();
                }
                return info;
            }).share();
        }
        if (metadata.valid() && !printDpi.isEmpty())
            break;
        header.slice(1 + length);
    }
    return metadata;
}

static ImageContent::Metadata rawMetadata(const QImage &img)
{
    // Extract the text before shrinking so the original raster can be released.
    easyexif::EXIFInfo info;
    info.Make = img.text("Make").toStdString();
    info.Model = img.text("Model").toStdString();
    info.Orientation = img.text("Orientation").toInt();
    info.BitsPerSample = img.text("BitsPerSample").toInt();
    info.Software = img.text("Software").toStdString();
    info.DateTime = img.text("DateTime").toStdString();
    info.ExposureTime = img.text("ExposureTime").toDouble();
    info.FNumber = img.text("FNumber").toDouble();
    info.ISOSpeedRatings = img.text("ISOSpeedRatings").toInt();
    info.Flash = img.text("Flash").toInt();
    info.ImageWidth = img.text("ImageWidth").toInt();
    info.ImageHeight = img.text("ImageHeight").toInt();
    std::promise<easyexif::EXIFInfo> result;
    result.set_value(std::move(info));
    return result.get_future().share();
}

DirectoryImage ImageDecoder::readFile(const QString &path, const QString &name, std::atomic<QSize> *header) const
{
    QV_TRACE(DirectoryJob);
    auto bytes = FileLoaderDirectory::readFile(path);
    auto page = decode(name, bytes, {}, header);
    return {std::move(page), std::move(bytes)};
}

ImageContent ImageDecoder::decode(const QString &path, QByteArray bytes, QSize viewport, std::atomic<QSize> *header) const
{
    QV_TRACE(DecodePage);
    if (bytes.isEmpty())
        return ImageContent(path, 0);
    const QSize limit(options.textureLimit, options.textureLimit);
    const bool shrink = !options.dontShrink;
    auto format = ImageFormats::pageHint(path);
    for (;;) {
        QBuffer buffer(&bytes);

        QImageReader reader(&buffer, format);

        if (!reader.canRead()) {
            // Retry by content once. The bytes cannot change between attempts.
            if (format.isEmpty())
                return ImageContent(path, bytes.length());
            format.clear();
            continue;
        }

        if (format == "svg") {
            const QSize baseSize = reader.size();
            if (baseSize.isEmpty())
                return ImageContent(path, bytes.length());
            const QSize size = baseSize.scaled(QSize(3840, 2160), Qt::KeepAspectRatio);
            if (header)
                header->store(size, std::memory_order_relaxed);
            const auto &method = options.svg;
            QImage image;
            if (method == "imageformat") {
                reader.setScaledSize(size);
                image = reader.read();
            } else {
                image = QImage(size, QImage::Format_ARGB32);
                if (image.isNull())
                    return ImageContent(path, bytes.length());
                image.fill(Qt::transparent);
                QPainter painter(&image);
                if (method == "qtsvg") {
                    QSvgRenderer renderer(bytes);
                    if (!renderer.isValid())
                        return ImageContent(path, bytes.length());
                    renderer.render(&painter);
                } else {
                    auto renderer = std::make_shared<QSVGRenderer>();
                    auto document = SVGDocument::CreateSVGDocument(bytes.constData(), renderer);
                    if (!document)
                        return ImageContent(path, bytes.length());
                    painter.setWindow(0, 0, baseSize.width(), baseSize.height());
                    renderer->SetPainter(&painter);
                    document->Render();
                }
            }
            return ImageContent(std::move(image), path, size, bytes.length());
        }

        if (!firstFrameOnly && reader.supportsAnimation()) {
            ImageContent ic(path, bytes.length());
            ic.printDpi = PrintResolution::fromImage(bytes, {});
            ic.animation = QvMovie(bytes, format);
            ic.originalSize = reader.size();
            return ic;
        }

        if (format == "apng") {
            format = ImageFormats::extensions().contains("lodepng") ? "lodepng" : "png";
            continue;
        }
        // Apply the image handler's transform once, before caching, fitting
        // or copying the pixels. Keep the original camera tags for the pane.
        reader.setAutoTransform(true);
        const auto transform = reader.transformation();
        QSize baseSize = reader.size();
        if (header)
            header->store(transform.testFlag(QImageIOHandler::TransformationRotate90)
                              ? baseSize.transposed() : baseSize, std::memory_order_relaxed);
        if (reader.format() == ImageFormats::turboJpeg && !options.fastDct)
            reader.setQuality(0);
        // Prefer decoder-side scaling, including the stock Qt JPEG plugin.
        if (shrink && !baseSize.isEmpty() && baseSize.boundedTo(limit) != baseSize
                && reader.supportsOption(QImageIOHandler::ScaledSize))
            reader.setScaledSize(baseSize.scaled(limit, Qt::KeepAspectRatio).expandedTo({1, 1}));

        QImage src;
        QSizeF printDpi;
        const bool jpeg = bytes.startsWith("\xff\xd8");
        ImageContent ic(path, bytes.length());
        {
            // The input is a complete in-memory snapshot. Retrying a failed
            // decoder cannot supply missing bytes and holds up prefetch and exit.
            QV_TRACE(ReadImage);
            const QImage tmp = reader.read();
            if (tmp.isNull())
                return ic;
            if (baseSize.isEmpty())
                baseSize = tmp.size();
            if (!jpeg)
                printDpi = PrintResolution::fromImage(bytes, tmp);
            QV_TRACE(PackPixels);
            src = QZimg::toPackedImage(tmp);
            if (src.isNull())
                return ic;
        }

        ImageContent::Metadata info;
        if (jpeg)
            info = jpegMetadata(QByteArrayView(bytes).sliced(2), baseSize, printDpi);
        else if (ImageFormats::hasRawMetadata(path))
            info = rawMetadata(src);
        if (transform.testFlag(QImageIOHandler::TransformationRotate90)) {
            baseSize.transpose();
            printDpi.transpose();
        }

        if (shrink && src.size().boundedTo(limit) != src.size()) {
            const QSize target = src.size().scaled(limit, Qt::KeepAspectRatio).expandedTo({1, 1});
            src = src.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            if (src.isNull())
                return ic;
        }
        ic = ImageContent(std::move(src), path, baseSize, bytes.length(), std::move(info));
        ic.printDpi = printDpi;
        if (!viewport.isEmpty())
            ic.prefit(viewport, filter);
        return ic;
    }
}
