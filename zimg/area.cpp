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

    Axis(int src, int dst, int offset, int count) : footprint(src / std::gcd(src, dst)), unit(dst / std::gcd(src, dst))
    {
        spans.reserve(count);
        for (int i = 0; i < count; ++i) {
            const auto begin = uint64_t(offset + i) * footprint;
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
void replicate(const QImage &image, QImage &result, QSize target, QRect window)
{
    const int dx = target.width() / image.width(), dy = target.height() / image.height();
    const int left = window.x() / dx, top = window.y() / dy;
    const int lead = std::min(window.width(), (dx - window.x() % dx) % dx);
    const int whole = (window.width() - lead) / dx;
    const int tail = window.width() - lead - whole * dx;
    const auto *pixels = image.constBits();
    const auto srcStride = image.bytesPerLine();
    auto *dest = result.bits();
    const auto stride = result.bytesPerLine();
    const auto work = qint64(result.width()) * result.height();
    parallelRows(window.bottom() / dy - top + 1, 1, workerCount(work), [&](unsigned, int begin, int end) {
        for (int y = top + begin; y < top + end; ++y) {
            const auto *in = reinterpret_cast<const QRgb *>(pixels + y * srcStride) + left;
            const int start = std::max(0, y * dy - window.y());
            const int stop = std::min(window.height(), (y + 1) * dy - window.y());
            auto *row = reinterpret_cast<QRgb *>(dest + start * stride);
            if (lead)
                std::fill_n(row, lead, *in++);
            auto *out = row + lead;
            if (dx == 1) {
                std::memcpy(out, in, stride);
            } else if (dx == 2) {
                for (int x = 0; x < whole; ++x)
                    out[2*x] = out[2*x + 1] = in[x];
            } else {
                for (int x = 0; x < whole; ++x)
                    std::fill_n(out + x * dx, dx, in[x]);
            }
            if (tail)
                std::fill_n(out + whole * dx, tail, in[whole]);
            for (int j = start + 1; j < stop; ++j)
                std::memcpy(dest + j * stride, row, stride);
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
void integrate(const QImage &image, QImage &result, QSize target, QRect window)
{
    const Axis columns(image.width(), target.width(), window.x(), window.width());
    const Axis rows(image.height(), target.height(), window.y(), window.height());
    // Include premultiplication and half a divisor for rounding.
    constexpr unsigned maxSample = alpha ? 255 * 255 + 128 : 256;
    const uint64_t area = uint64_t(columns.footprint) * rows.footprint;
    if (area <= std::numeric_limits<uint32_t>::max() / maxSample)
        integrateSpans<alpha, uint32_t>(image, result, columns, rows);
    else
        integrateSpans<alpha, uint64_t>(image, result, columns, rows);
}
}

QImage areaScale(const QImage &image, QSize target, QRect window)
{
    if (window.isNull())
        window = QRect({}, target);
    if (window.isEmpty() || !QRect({}, target).contains(window))
        return {};
    QImage result(window.size(), image.format());
    if (result.isNull())
        return {};
    try {
        if (!(target.width() % image.width()) && !(target.height() % image.height()))
            replicate(image, result, target, window);
        else if (image.hasAlphaChannel())
            integrate<true>(image, result, target, window);
        else
            integrate<false>(image, result, target, window);
    } catch (const std::bad_alloc &) {
        return {};
    }
    return result;
}
}
