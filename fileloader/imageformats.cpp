#include "imageformats.h"

#include <QFileInfo>
#include <QImageReader>

namespace ImageFormats {
static const QStringList jpegAliases{"jif", "jfif", "jfi"};

const QStringList &extensions()
{
    static const auto formats = [] {
        QStringList result;
        const auto supported = QImageReader::supportedImageFormats();
        for (const auto &format : supported)
            result.append(QString::fromLatin1(format).toLower());
        if (result.contains("jpg") || result.contains("jpeg"))
            result.append(jpegAliases);
        result.removeDuplicates();
        result.sort();
        return result;
    }();
    return formats;
}

static QString suffix(const QString &path)
{
    return QFileInfo(path).suffix().toLower();
}

bool isImage(const QString &path)
{
    return extensions().contains(suffix(path));
}

QByteArray hint(const QString &path)
{
    const auto ext = suffix(path);
    return ext == "jpeg" || jpegAliases.contains(ext) ? QByteArray("jpg") : ext.toLatin1();
}

bool hasRawMetadata(const QString &path)
{
    static const QStringList formats{"crw", "cr2", "arw", "nef", "raf", "dng", "tif", "tiff"};
    return formats.contains(suffix(path));
}

QByteArray pageHint(const QString &path)
{
    const auto format = hint(path);
    if (format == "jpg" && extensions().contains(turboJpeg))
        return turboJpeg;
    if (format == "png" && extensions().contains("apng"))
        return "apng";
    return format;
}
}
