#include "qluminor.h"
#include "luminor.h"
#include "luminor_rgba.h"
#include "HalideBuffer.h"

using namespace Halide::Runtime;

QLuminor::QLuminor(QObject *parent) : QObject(parent)
{
}

QImage QLuminor::toLuminor(const QImage &src, float brightness, float contrast, float gamma)
{
    if (src.isNull())
        return {};

    QImage input = src;
    switch (input.format()) {
    case QImage::Format_Grayscale8:
    case QImage::Format_RGB888:
    case QImage::Format_RGB32:
    case QImage::Format_RGBX8888:
    case QImage::Format_ARGB32:
    case QImage::Format_RGBA8888:
        break;
    default:
        // Luminor expects straight 8-bit components, never palette indices.
        input = src.convertToFormat(QImage::Format_RGBA8888);
    }

    // Both generators vectorize x by 16 and abort on a narrower buffer.
    constexpr int minWidth = 16;
    if (input.width() < minWidth)
        input = input.copy(0, 0, minWidth, input.height());
    QImage result(input.size(), input.format());
    if (result.isNull())
        return src;

    const bool fourChannels = input.depth() == 32;
    const auto wrap = [fourChannels](const QImage &image, uchar *data) {
        // The non-alpha kernel applies the same lookup to each byte. Flatten
        // only the visible row, retaining Qt's stride between adjacent rows.
        auto buffer = fourChannels
            ? Buffer<uint8_t>::make_interleaved(data, image.width(), image.height(), 4)
            : Buffer<uint8_t>(data, image.width() * (image.depth() / 8), image.height(), 1);
        buffer.raw_buffer()->dim[1].stride = int(image.bytesPerLine());
        return buffer;
    };
    auto in = wrap(input, const_cast<uchar *>(input.constBits()));
    auto out = wrap(result, result.bits());
    const auto filter = fourChannels ? luminor_rgba : luminor;
    if (filter(in, brightness, contrast, gamma, out) != 0)
        return src;

    result.setColorSpace(src.colorSpace());
    result.setDevicePixelRatio(src.devicePixelRatio());
    return src.width() < minWidth ? result.copy(src.rect()) : result;
}

