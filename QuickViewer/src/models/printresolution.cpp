#include "printresolution.h"
#include <QImage>
#include <QtEndian>

namespace PrintResolution {

static QSizeF density(qreal x, qreal y, qreal unitsPerInch)
{
    return x > 0 && y > 0 ? QSizeF(x * unitsPerInch, y * unitsPerInch) : QSizeF();
}

// Only the primary TIFF directory describes the printed image. Camera focal
// plane resolution and the embedded thumbnail have unrelated physical sizes.
QSizeF fromTiff(QByteArrayView tiff)
{
    if (tiff.size() < 8)
        return {};
    const bool little = tiff.startsWith("II");
    if (!little && !tiff.startsWith("MM"))
        return {};
    const auto word = [little](const char *p) {
        return little ? qFromLittleEndian<quint16>(p) : qFromBigEndian<quint16>(p);
    };
    const auto dword = [little](const char *p) {
        return little ? qFromLittleEndian<quint32>(p) : qFromBigEndian<quint32>(p);
    };
    const auto offset = dword(tiff.data() + 4);
    if (word(tiff.data() + 2) != 42 || offset < 8 || offset > tiff.size() - 2)
        return {};

    const auto entries = word(tiff.data() + offset);
    if (entries > (tiff.size() - offset - 2) / 12)
        return {};
    quint16 unit = 2; // TIFF defaults to inches.
    qreal x = 0, y = 0;
    for (int i = 0; i < entries; ++i) {
        const auto *field = tiff.data() + offset + 2 + i * 12;
        const auto tag = word(field);
        if (tag == 0x0128) {
            if (word(field + 2) != 3 || dword(field + 4) != 1)
                return {};
            unit = word(field + 8);
        } else if (tag == 0x011a || tag == 0x011b) {
            const auto value = dword(field + 8);
            if (word(field + 2) != 5 || dword(field + 4) != 1 || value > tiff.size() - 8)
                return {};
            const auto *rational = tiff.data() + value;
            const auto divisor = dword(rational + 4);
            if (!divisor)
                return {};
            (tag == 0x011a ? x : y) = qreal(dword(rational)) / divisor;
        }
    }
    return unit == 2 || unit == 3 ? density(x, y, unit == 3 ? 2.54 : 1.0) : QSizeF();
}

QSizeF fromJfif(QByteArrayView segment)
{
    if (segment.size() < 12 || !segment.startsWith(QByteArrayView("JFIF\0", 5)))
        return {};
    const auto unit = segment[7];
    if (unit != 1 && unit != 2)
        return {}; // Unit zero only describes an aspect ratio.
    return density(qFromBigEndian<quint16>(segment.data() + 8),
                   qFromBigEndian<quint16>(segment.data() + 10), unit == 2 ? 2.54 : 1.0);
}

static QSizeF pngResolution(QByteArrayView chunks)
{
    QSizeF exif;
    while (chunks.size() >= 12) {
        const auto type = chunks.sliced(4, 4);
        const auto length = qFromBigEndian<quint32>(chunks.data());
        if (type == "IEND" || length > chunks.size() - 12)
            break;
        if (type == "pHYs" && length == 9 && chunks[16] == 1) {
            const auto dpi = density(qFromBigEndian<quint32>(chunks.data() + 8),
                                     qFromBigEndian<quint32>(chunks.data() + 12), 0.0254);
            if (!dpi.isEmpty())
                return dpi;
        }
        // eXIf may follow IDAT. Skip compressed data by chunk length.
        if (type == "eXIf")
            exif = fromTiff(chunks.sliced(8, length));
        chunks.slice(qsizetype(length) + 12);
    }
    return exif;
}

static QSizeF webpResolution(QByteArrayView chunks)
{
    while (chunks.size() >= 8) {
        const auto length = qFromLittleEndian<quint32>(chunks.data() + 4);
        const qsizetype padded = qsizetype(length) + (length & 1);
        if (padded > chunks.size() - 8)
            break;
        if (chunks.startsWith("EXIF")) {
            auto exif = chunks.sliced(8, length);
            if (exif.startsWith(QByteArrayView("Exif\0\0", 6)))
                exif.slice(6);
            return fromTiff(exif);
        }
        chunks.slice(padded + 8);
    }
    return {};
}

QSizeF fromImage(QByteArrayView bytes, const QImage &decoded)
{
    if (bytes.startsWith("\x89PNG\r\n\x1a\n"))
        return pngResolution(bytes.sliced(8));
    if (bytes.startsWith("II") || bytes.startsWith("MM"))
        return fromTiff(bytes);
    if (bytes.startsWith("RIFF") && bytes.size() >= 12 && bytes.sliced(8, 4) == "WEBP")
        return webpResolution(bytes.sliced(12));
    if (bytes.startsWith("BM") && bytes.size() >= 54 && qFromLittleEndian<quint32>(bytes.data() + 14) >= 40)
        return density(qFromLittleEndian<qint32>(bytes.data() + 38),
                       qFromLittleEndian<qint32>(bytes.data() + 42), 0.0254);

    // Other handlers may provide a resolution directly. An untagged QImage
    // also has a platform default, which is not evidence of a print size.
    if (decoded.isNull())
        return {};
    static const QImage untagged(1, 1, QImage::Format_RGB32);
    if (decoded.dotsPerMeterX() == untagged.dotsPerMeterX() && decoded.dotsPerMeterY() == untagged.dotsPerMeterY())
        return {};
    return density(decoded.dotsPerMeterX(), decoded.dotsPerMeterY(), 0.0254);
}
}
