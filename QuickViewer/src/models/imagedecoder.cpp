#include "imagedecoder.h"
#include "fileloaderdirectory.h"
#include "viewertrace.h"

#include <QSvgRenderer>
#include "imageformats.h"
#include "exif.h"
#include "qzimg.h"
#include "svgnative/SVGDocument.h"
#include "svgnative/ports/qt/QSVGRenderer.h"

using namespace SVGNative;

static void parseExifTextExtents(const QImage &img, easyexif::EXIFInfo &info)
{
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
}

DirectoryImage ImageDecoder::readFile(const QString &path, const QString &name) const
{
    QV_TRACE(DirectoryJob);
    auto bytes = FileLoaderDirectory::readFile(path);
    auto page = decode(name, bytes);
    return {std::move(page), std::move(bytes)};
}

ImageContent ImageDecoder::decode(const QString &path, QByteArray bytes, QSize viewport) const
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

        if (reader.supportsAnimation()) {
            ImageContent ic(path, bytes.length());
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
        if (reader.format() == ImageFormats::turboJpeg && !options.fastDct)
            reader.setQuality(0);
        // Prefer decoder-side scaling, including the stock Qt JPEG plugin.
        if (shrink && !baseSize.isEmpty() && baseSize.boundedTo(limit) != baseSize
                && reader.supportsOption(QImageIOHandler::ScaledSize))
            reader.setScaledSize(baseSize.scaled(limit, Qt::KeepAspectRatio).expandedTo({1, 1}));

        QImage src;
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
            QV_TRACE(PackPixels);
            src = QZimg::toPackedImage(tmp);
            if (src.isNull())
                return ic;
        }

        std::shared_ptr<easyexif::EXIFInfo> info;
        if (bytes.startsWith("\xff\xd8")) {
            info = std::make_shared<easyexif::EXIFInfo>();
            if (info->parseFrom(reinterpret_cast<const unsigned char *>(bytes.constData()), bytes.size())
                    == PARSE_EXIF_SUCCESS) {
                if (!info->ImageWidth)
                    info->ImageWidth = baseSize.width();
                if (!info->ImageHeight)
                    info->ImageHeight = baseSize.height();
            }
        } else if (ImageFormats::hasRawMetadata(path)) {
            info = std::make_shared<easyexif::EXIFInfo>();
            parseExifTextExtents(src, *info);
        }
        if (transform.testFlag(QImageIOHandler::TransformationRotate90))
            baseSize.transpose();

        if (shrink && src.size().boundedTo(limit) != src.size()) {
            const QSize target = src.size().scaled(limit, Qt::KeepAspectRatio).expandedTo({1, 1});
            src = src.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            if (src.isNull())
                return ic;
        }
        ic = ImageContent(std::move(src), path, baseSize, bytes.length(), std::move(info));
        if (!viewport.isEmpty())
            ic.resizeToFit(viewport, effect);
        return ic;
    }
}
