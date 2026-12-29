#include "reduction.h"
#include "parallelrows.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <limits>
#include <numeric>
#include <vector>

namespace QZimg {
namespace {
// Work on the exact integer lattice shared by input and output pixel edges.
// Only the two boundary pixels can contribute less than a full pixel.
struct Span {
    int first, last;
    unsigned leading, trailing;
};

struct Axis {
    unsigned footprint, unit;
    std::vector<Span> spans;

    Axis(int src, int dst) : footprint(src / std::gcd(src, dst)), unit(dst / std::gcd(src, dst))
    {
        spans.reserve(dst);
        for (int i = 0; i < dst; ++i) {
            const auto begin = uint64_t(i) * footprint;
            const auto end = begin + footprint;
            const int first = int(begin / unit);
            const int last = int((end - 1) / unit);
            spans.push_back({first, last, std::min(footprint, unit - unsigned(begin % unit)),
                             1 + unsigned((end - 1) % unit)});
        }
    }
};

// Integral enlargement reduces to duplicating pixels, including their
// original straight alpha. Generate each distinct row only once.
void replicate(const QImage &image, QImage &result)
{
    const int dx = result.width() / image.width(), dy = result.height() / image.height();
    const auto *pixels = image.constBits();
    const auto srcStride = image.bytesPerLine();
    auto *dest = result.bits();
    const auto stride = result.bytesPerLine();
    const auto work = qint64(result.width()) * result.height();
    parallelRows(image.height(), 1, workerCount(work), [&](unsigned, int begin, int end) {
        for (int y = begin; y < end; ++y) {
            const auto *in = reinterpret_cast<const QRgb *>(pixels + y * srcStride);
            auto *out = reinterpret_cast<QRgb *>(dest + y * dy * stride);
            if (dx == 1) {
                std::memcpy(out, in, stride);
            } else if (dx == 2) {
                for (int x = 0; x < image.width(); ++x)
                    out[2*x] = out[2*x + 1] = in[x];
            } else {
                for (int x = 0; x < image.width(); ++x)
                    std::fill_n(out + x * dx, dx, in[x]);
            }
            for (int j = 1; j < dy; ++j)
                std::memcpy(dest + (y * dy + j) * stride, out, stride);
        }
    });
}

template<bool alpha, typename Sum>
void integrateSpans(const QImage &image, QImage &result, const Axis &columns, const Axis &rows)
{
    const Sum area = Sum(columns.footprint) * rows.footprint;
    const int shift = std::has_single_bit(area) ? std::countr_zero(area) : -1;
    const auto *source = image.constBits();
    const auto srcStride = image.bytesPerLine();
    auto *dest = result.bits();
    const auto stride = result.bytesPerLine();
    const auto work = qint64(std::max(image.width(), result.width())) * std::max(image.height(), result.height());
    parallelRows(result.height(), 1, workerCount(work), [&](unsigned, int begin, int end) {
        for (int y = begin; y < end; ++y) {
            const auto &v = rows.spans[y];
            auto *out = reinterpret_cast<QRgb *>(dest + y * stride);
            for (const auto &h : columns.spans) {
                Sum red = 0, green = 0, blue = 0, weight = 0;
                for (int sy = v.first; sy <= v.last; ++sy) {
                    const auto *row = reinterpret_cast<const QRgb *>(source + sy * srcStride);
                    const Sum dy = sy == v.first ? v.leading : sy == v.last ? v.trailing : rows.unit;
                    for (int sx = h.first; sx <= h.last; ++sx) {
                        const auto dx = sx == h.first ? h.leading : sx == h.last ? h.trailing : columns.unit;
                        const QRgb p = row[sx];
                        const auto w = dx * dy * (alpha ? qAlpha(p) : 1);
                        if constexpr (alpha)
                            weight += w;
                        red += w * qRed(p);
                        green += w * qGreen(p);
                        blue += w * qBlue(p);
                    }
                }
                // Unpremultiply once, after integrating both axes.
                const auto divisor = alpha ? std::max<Sum>(1, weight) : area;
                const auto channel = [=](Sum total) {
                    const auto rounded = total + divisor / 2;
                    return int(!alpha && shift >= 0 ? rounded >> shift : rounded / divisor);
                };
                const int a = alpha ? int((weight + area / 2) / area) : 255;
                *out++ = a ? qRgba(channel(red), channel(green), channel(blue), a) : 0;
            }
        }
    });
}

template<bool alpha>
void integrate(const QImage &image, QImage &result)
{
    const Axis columns(image.width(), result.width());
    const Axis rows(image.height(), result.height());
    // Include premultiplication and half a divisor for rounding.
    constexpr unsigned maxSample = alpha ? 255 * 255 + 128 : 256;
    const uint64_t area = uint64_t(columns.footprint) * rows.footprint;
    if (area <= std::numeric_limits<uint32_t>::max() / maxSample)
        integrateSpans<alpha, uint32_t>(image, result, columns, rows);
    else
        integrateSpans<alpha, uint64_t>(image, result, columns, rows);
}
}

QImage areaScale(const QImage &image, QSize target)
{
    QImage result(target, image.format());
    if (result.isNull())
        return {};
    try {
        if (!(target.width() % image.width()) && !(target.height() % image.height()))
            replicate(image, result);
        else if (image.hasAlphaChannel())
            integrate<true>(image, result);
        else
            integrate<false>(image, result);
    } catch (const std::bad_alloc &) {
        return {};
    }
    return result;
}
}
