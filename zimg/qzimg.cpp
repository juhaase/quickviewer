#include <QtGui>
#include <memory>
#include <numeric>

#include "qzimg.h"
#include "reduction.h"
#ifdef QV_WITH_D3D11
#include "gpu.h"
#endif
#include "pixelrows.h"
#include "api/zimg++.hpp"
#include "aligned_malloc.h"

template<class Byte>
struct Callback {
    const zimgxx::zimage_buffer &rgb;
    const zimgxx::zimage_buffer *alpha;
    Byte *pixels;
    qsizetype stride;
    const QZimg::PixelRows &ops = QZimg::pixelRows();
};

static std::pair<zimgxx::zimage_buffer, std::shared_ptr<void>> allocate_buffer(const zimgxx::zimage_format &format, unsigned count)
{
    zimgxx::zimage_buffer buffer;
    std::shared_ptr<void> handle;
    unsigned char *ptr;

    unsigned mask = zimg_select_buffer_mask(count);
    size_t channel_size[3] = { 0 };
    size_t pixel_size;

    count = (mask == ZIMG_BUFFER_MAX) ? format.height : mask + 1;

    if (format.pixel_type == ZIMG_PIXEL_FLOAT)
        pixel_size = sizeof(float);
    else if (format.pixel_type == ZIMG_PIXEL_WORD || format.pixel_type == ZIMG_PIXEL_HALF)
        pixel_size = sizeof(uint16_t);
    else
        pixel_size = sizeof(uint8_t);

    for (unsigned p = 0; p < (format.color_family == ZIMG_COLOR_GREY ? 1U : 3U); ++p) {
        unsigned count_plane = p ? count : count >> format.subsample_h;
        unsigned mask_plane = (mask == ZIMG_BUFFER_MAX) ? mask : mask >> format.subsample_h;
        size_t row_size = format.width * pixel_size;
        ptrdiff_t stride = row_size % 64 ? row_size - row_size % 64 + 64 : row_size;

        buffer.mask(p) = mask_plane;
        buffer.stride(p) = stride;
        channel_size[p] = static_cast<size_t>(stride) * count_plane;
    }

    handle.reset(aligned_malloc(channel_size[0] + channel_size[1] + channel_size[2], 64), &aligned_free);
    if (!handle)
        throw std::bad_alloc();
    ptr = static_cast<unsigned char *>(handle.get());

    for (unsigned p = 0; p < (format.color_family == ZIMG_COLOR_GREY ? 1U : 3U); ++p) {
        buffer.data(p) = ptr;
        ptr += channel_size[p];
    }

    return{ buffer, handle };
}

static std::shared_ptr<void> allocate_buffer(size_t size)
{
    std::shared_ptr<void> buffer(aligned_malloc(size, 64), &aligned_free);
    if (size && !buffer)
        throw std::bad_alloc();
    return buffer;
}

template<typename T>
static QZimg::Planes<T> planes(const zimgxx::zimage_buffer &buffer, unsigned row, unsigned left)
{
    return {static_cast<T *>(buffer.line_at(row, 0)) + left,
            static_cast<T *>(buffer.line_at(row, 1)) + left,
            static_cast<T *>(buffer.line_at(row, 2)) + left};
}

// Each zimg callback covers a horizontal slice of one scanline.
static int unpack_image(void *user, unsigned row, unsigned left, unsigned right)
{
    const auto &cb = *static_cast<const Callback<const uchar> *>(user);
    const auto *pixels = reinterpret_cast<const uint32_t *>(cb.pixels + row * cb.stride) + left;
    if (cb.alpha) {
        auto *alpha = static_cast<uint8_t *>(cb.alpha->line_at(row)) + left;
        cb.ops.unpackAlpha(pixels, planes<uint16_t>(cb.rgb, row, left), alpha, right - left);
    } else {
        cb.ops.unpack(pixels, planes<uint8_t>(cb.rgb, row, left), right - left);
    }
    return 0;
}

static int pack_image(void *user, unsigned row, unsigned left, unsigned right)
{
    const auto &cb = *static_cast<const Callback<uchar> *>(user);
    auto *pixels = reinterpret_cast<uint32_t *>(cb.pixels + row * cb.stride) + left;
    if (cb.alpha) {
        const auto *alpha = static_cast<const uint8_t *>(cb.alpha->line_at(row)) + left;
        cb.ops.packAlpha(pixels, planes<const uint16_t>(cb.rgb, row, left), alpha, right - left);
    } else {
        cb.ops.pack(pixels, planes<const uint8_t>(cb.rgb, row, left), right - left);
    }
    return 0;
}

QImage QZimg::toPackedImage(const QImage &src)
{
    if (src.isNull() || src.format() == QImage::Format_RGB32 || src.format() == QImage::Format_ARGB32)
        return src;
    return src.convertToFormat(src.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
}

static zimg_graph_builder_params resizeParameters(QZimg::FilterMode mode)
{
    zimg_graph_builder_params params;
    zimg_graph_builder_params_default(&params, ZIMG_API_VERSION);
    switch (mode) {
    case QZimg::ResizeSpline16: params.resample_filter = ZIMG_RESIZE_SPLINE16; break;
    case QZimg::ResizeSpline36: params.resample_filter = ZIMG_RESIZE_SPLINE36; break;
    case QZimg::ResizeLanczos3:
        params.resample_filter = ZIMG_RESIZE_LANCZOS;
        params.filter_param_a = 3.0;
        break;
    default:
        // Keep QuickViewer's Mitchell-Netravali bicubic when zimg defaults to Catmull-Rom.
        params.resample_filter = ZIMG_RESIZE_BICUBIC;
        params.filter_param_a = params.filter_param_b = 1.0 / 3.0;
        break;
    }
    return params;
}

static QImage scaledRGB(const QImage &img, zimgxx::zimage_format in_format, zimgxx::zimage_format out_format, QZimg::FilterMode mode)
{
    QImage oimg(QSize(out_format.width, out_format.height), img.format());
    if (oimg.isNull())
        return {};
    try {
        const auto params = resizeParameters(mode);

        zimgxx::FilterGraph graph{ zimgxx::FilterGraph::build(in_format, out_format, &params) };
        unsigned input_buffering = graph.get_input_buffering();
        unsigned output_buffering = graph.get_output_buffering();
        size_t tmp_size = graph.get_tmp_size();

        auto in_buf = allocate_buffer(in_format, input_buffering);
        auto out_buf = allocate_buffer(out_format, output_buffering);
        auto tmp_buf = allocate_buffer(tmp_size);

        Callback<const uchar> unpack_cb_data{in_buf.first, nullptr, img.constBits(), img.bytesPerLine()};
        Callback<uchar> pack_cb_data{out_buf.first, nullptr, oimg.bits(), oimg.bytesPerLine()};

        graph.process(in_buf.first.as_const(), out_buf.first, tmp_buf.get(),
                      unpack_image, &unpack_cb_data, pack_image, &pack_cb_data);
    } catch (const zimgxx::zerror &e) {
        qWarning() << e.code << e.msg;
        return {};
    } catch (const std::bad_alloc &) {
        return {};
    }
    return oimg;

}

static QImage scaledARGB(const QImage &img, zimgxx::zimage_format in_format, zimgxx::zimage_format out_format,
                  zimgxx::zimage_format in_format_alpha, zimgxx::zimage_format out_format_alpha, QZimg::FilterMode mode)
{
    QImage oimg(QSize(out_format.width, out_format.height), img.format());
    if (oimg.isNull())
        return {};
    try {
        const auto params = resizeParameters(mode);

        zimgxx::FilterGraph graph{ zimgxx::FilterGraph::build(in_format, out_format, &params) };
        zimgxx::FilterGraph graph_alpha{ zimgxx::FilterGraph::build(in_format_alpha, out_format_alpha, &params) };

        unsigned input_buffering = std::max(graph.get_input_buffering(), graph_alpha.get_input_buffering());
        unsigned output_buffering = std::max(graph.get_output_buffering(), graph_alpha.get_output_buffering());
        size_t tmp_size = std::max(graph.get_tmp_size(), graph_alpha.get_tmp_size());

        auto in_rgb_buf = allocate_buffer(in_format, input_buffering);
        auto in_alpha_plane_buf = allocate_buffer(in_format_alpha, ZIMG_BUFFER_MAX);

        auto out_rgb_plane_buf = allocate_buffer(out_format, ZIMG_BUFFER_MAX);
        auto out_alpha_buf = allocate_buffer(out_format_alpha, output_buffering);

        auto tmp_buf = allocate_buffer(tmp_size);

        Callback<const uchar> unpack_cb_data{in_rgb_buf.first, &in_alpha_plane_buf.first, img.constBits(), img.bytesPerLine()};
        Callback<uchar> pack_cb_data{out_rgb_plane_buf.first, &out_alpha_buf.first, oimg.bits(), oimg.bytesPerLine()};

        graph.process(in_rgb_buf.first.as_const(), out_rgb_plane_buf.first, tmp_buf.get(), unpack_image, &unpack_cb_data, nullptr, nullptr);
        graph_alpha.process(in_alpha_plane_buf.first.as_const(), out_alpha_buf.first, tmp_buf.get(), nullptr, nullptr, pack_image, &pack_cb_data);
    } catch (const zimgxx::zerror &e) {
        qWarning() << e.code << e.msg;
        return {};
    } catch (const std::bad_alloc &) {
        return {};
    }
    return oimg;

}

bool QZimg::supportsWindow(QSize source, QSize target, FilterMode mode)
{
    if (source.isEmpty() || target.width() < source.width() || target.height() < source.height()
            || target == source)
        return false;
    if (isEwa(mode) || mode == ResizeArea)
        return true;
    // A subimage must begin and end on the same input/output lattice.
    // Reject ratios that would require padding by most of the image.
    const auto simple = [](int src, int dst) { return dst / std::gcd(src, dst) <= 16; };
    return simple(source.width(), target.width()) && simple(source.height(), target.height());
}

namespace {
struct Span {
    int start, length, offset, scaled;
};

Span paddedSpan(int src, int dst, int pos, int count, int halo)
{
    const int blocks = std::gcd(src, dst);
    const int in = src / blocks, out = dst / blocks;
    const int extra = (halo + in - 1) / in;
    const int first = std::max(0, pos / out - extra);
    const int end = std::min(blocks, (pos + count - 1) / out + 1 + extra);
    return {first * in, (end - first) * in, pos - first * out, (end - first) * out};
}
}

QImage QZimg::scaled(const QImage &src, const QSize &newsize, Qt::AspectRatioMode aspectMode,
                     QZimg::FilterMode mode, bool sigmoid, QRect window)
{
    if (src.isNull() || newsize.isEmpty())
        return {};
    const auto target = src.size().scaled(newsize, aspectMode).expandedTo(QSize(1, 1));
    if (!window.isNull()) {
        if (window.isEmpty() || !QRect({}, target).contains(window) || !supportsWindow(src.size(), target, mode))
            return {};
        if (!isEwa(mode) && mode != ResizeArea) {
#ifdef QV_WITH_D3D11
            // Cropping the input loses the resident texture. Keep it across
            // zooms and pans for the two-pass sigmoid Lanczos shader.
            if (sigmoid && usesSigmoid(mode, src.size(), target)
                    && qint64(target.width()) * target.height() >= 1024 * 1024) {
                auto result = gpu::reduce(toPackedImage(src), target, mode, true, window);
                if (!result.isNull()) {
                    result.setColorSpace(src.colorSpace());
                    return result;
                }
            }
#endif
            // Keep the entire kernel support outside the returned pixels.
            // MKS uses up to five source pixels on either side.
            constexpr int halo = 6;
            const auto x = paddedSpan(src.width(), target.width(), window.x(), window.width(), halo);
            const auto y = paddedSpan(src.height(), target.height(), window.y(), window.height(), halo);
            const auto crop = src.copy(x.start, y.start, x.length, y.length);
            const auto padded = scaled(crop, {x.scaled, y.scaled}, Qt::IgnoreAspectRatio, mode, sigmoid);
            if (padded.isNull())
                return {};
            if (padded.size() == window.size())
                return padded;
            return padded.copy(x.offset, y.offset, window.width(), window.height());
        }
    }
    // Large manual zooms can be painted directly without caching a full raster.
    const int limit = QImageReader::allocationLimit();
    const QSize output = window.isNull() ? target : window.size();
    if (limit > 0 && qint64(output.width()) * output.height() > qint64(limit) * 1024 * 1024 / 4)
        return {};
    const QImage img = toPackedImage(src);
    if (img.isNull() || img.size() == target)
        return img;
    const qint64 pixels = qint64(img.width()) * img.height();
    sigmoid = sigmoid && usesSigmoid(mode, img.size(), target);
    QImage accelerated;
#ifdef QV_WITH_D3D11
    // For modest source images MKS zoom is faster on the CPU than a
    // GPU round trip. EWA benefits even when only the output is large.
    if (mode != ResizeArea && (pixels >= 4 * 1024 * 1024
            || ((isEwa(mode) || sigmoid) && qint64(target.width()) * target.height() >= 1024 * 1024)))
        accelerated = gpu::reduce(img, target, mode, sigmoid, window);
#endif
    if (accelerated.isNull()) {
        if (isEwa(mode))
            accelerated = ewaScale(img, target, mode, sigmoid, window);
        else if (mode == ResizeArea)
            accelerated = areaScale(img, target, window);
        else if (sigmoid || mode == ResizeMks2021 || pixels >= 2 * 1024 * 1024)
            accelerated = parallelReduce(img, target, mode, sigmoid);
    }
    if (!accelerated.isNull() || sigmoid || mode == ResizeArea || mode == ResizeMks2021 || isEwa(mode)) {
        accelerated.setColorSpace(img.colorSpace());
        return accelerated;
    }
    zimgxx::zimage_format in_format;
    in_format.width = img.width();
    in_format.height = img.height();

    in_format.subsample_w = 0;
    in_format.subsample_h = 0;

    in_format.pixel_type = img.format() == QImage::Format_RGB32 ? ZIMG_PIXEL_BYTE : ZIMG_PIXEL_WORD;
    in_format.color_family = ZIMG_COLOR_RGB;
//    in_format.matrix_coefficients = ZIMG_MATRIX_RGB;
    in_format.pixel_range = ZIMG_RANGE_FULL;

    zimgxx::zimage_format out_format = in_format;
    out_format.height = target.height();
    out_format.width = target.width();
    QImage oimg;
    if(img.format() == QImage::Format_RGB32)
        oimg = scaledRGB(img, in_format, out_format, mode);
    else {
        zimgxx::zimage_format in_format_alpha;
        in_format_alpha.width = img.width();
        in_format_alpha.height = img.height();
        in_format_alpha.pixel_type = ZIMG_PIXEL_BYTE;
//        in_format.matrix_coefficients = ZIMG_MATRIX_UNSPECIFIED;

        in_format_alpha.color_family = ZIMG_COLOR_GREY;
        in_format_alpha.pixel_range = ZIMG_RANGE_FULL;

        zimgxx::zimage_format out_format_alpha = in_format_alpha;
        out_format_alpha.height = out_format.height;
        out_format_alpha.width = out_format.width;

        oimg = scaledARGB(img, in_format, out_format, in_format_alpha, out_format_alpha, mode);
    }

    oimg.setColorSpace(img.colorSpace());
    return oimg;
}
