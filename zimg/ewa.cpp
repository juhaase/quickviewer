#include "ewa.h"
#include "parallelrows.h"
#include "pixelrows.h"
#include "reduction.h"
#include "sigmoid.h"
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <numbers>
#include <numeric>

namespace QZimg {
namespace {
// Match libplacebo's polar presets. Distances are in source pixels for
// enlargement and output pixels for reduction, independently on each axis.
constexpr double firstZero = 1.2196698912665045;
constexpr double thirdZero = 3.238315484166236;
constexpr double sharpen = 0.9812505837223707;
constexpr double radius(FilterMode mode)
{
    return mode == ResizeEwaLanczosSharp ? thirdZero * sharpen : 2.0;
}

// 2 J1(pi x) / (pi x), evaluated only when building the radial table.
// The power series converges over the three lobes we use and also works
// on platforms whose C++ library doesn't provide cylindrical Bessel functions.
double jinc(double x)
{
    const double r = std::numbers::pi * x / 2;
    double sum = 1.0, term = 1.0;
    for (int i = 1; i <= 26; ++i) {
        term *= -(r * r) / (i * (i + 1));
        sum += term;
    }
    return sum;
}

// Use the same two-pixel cubic on elliptical distance, with the
// Mitchell-Netravali or RobidouxSharp parameters baked into the table.
template<FilterMode mode>
double radialCubic(double r)
{
    static_assert(mode == ResizeEwaMitchell || mode == ResizeEwaRobidouxSharp);
    constexpr double b = mode == ResizeEwaMitchell ? 1.0 / 3 : 6 / (13 + 7 * std::numbers::sqrt2);
    constexpr double c = mode == ResizeEwaMitchell ? 1.0 / 3 : 7 / (2 + 12 * std::numbers::sqrt2);
    if (r < 1)
        return ((12 - 9*b - 6*c)*r*r*r + (-18 + 12*b + 6*c)*r*r + 6 - 2*b) / 6;
    return ((-b - 6*c)*r*r*r + (6*b + 30*c)*r*r + (-12*b - 48*c)*r + 8*b + 24*c) / 6;
}

template<FilterMode mode>
const auto &radialTable()
{
    static const auto samples = [] {
        std::array<double, EwaPlan::steps + 1> table{};
        for (int i = 0; i < EwaPlan::steps; ++i) {
            const double r = std::sqrt(double(i) / EwaPlan::steps);
            if constexpr (mode == ResizeEwaLanczosSharp)
                table[i] = jinc(thirdZero * r) * jinc(firstZero * r);
            else
                table[i] = radialCubic<mode>(2 * r);
        }
        return table;
    }();
    return samples;
}
}

EwaAxis::EwaAxis(int source, int target, double radius, int first, int count)
{
    const double scale = double(source) / target;
    const double extent = radius * std::max(1.0, scale);
    taps = int(std::min(double(source), std::ceil(2 * extent)));
    rows.resize(size_t(count) * (taps + 1));
    for (int i = 0; i < count; ++i) {
        // Keep the full raster's phase and clip only at true source edges.
        const double center = (first + i + 0.5) * scale - 0.5;
        auto *row = rows.data() + size_t(i) * (taps + 1);
        row[0] = int(std::clamp(std::ceil(center - extent), 0.0, double(source - taps)));
        for (int j = 0; j < taps; ++j) {
            const auto t = (row[0] + j - center) / extent;
            row[j + 1] = qRound(std::min(1.0, t * t) * EwaPlan::steps);
        }
    }
}

EwaPlan::EwaPlan(QSize src, QSize dst, FilterMode filter, bool hasAlpha, QRect window)
    : source(src), target(window.size()), full(dst), origin(window.topLeft()), mode(filter), alpha(hasAlpha),
      x(src.width(), dst.width(), radius(filter), origin.x(), target.width()),
      y(src.height(), dst.height(), radius(filter), origin.y(), target.height())
{
    // Keep extra headroom for signed lobes and premultiplied samples.
    // Large footprints use a wider CPU accumulator instead of losing precision.
    const double area = ewaFootprint(src, dst);
    wide = area > (alpha ? 16 : maxByteArea);
    const double scale = alpha && !wide ? 8192 / area : 16384;
    Q_ASSERT(isEwa(filter));
    const auto &table = filter == ResizeEwaLanczosSharp ? radialTable<ResizeEwaLanczosSharp>()
                      : filter == ResizeEwaMitchell ? radialTable<ResizeEwaMitchell>()
                      : radialTable<ResizeEwaRobidouxSharp>();
    weights.resize(steps + 1);
    for (int i = 0; i <= steps; ++i)
        weights[i] = qRound(table[i] * scale);
}

void EwaPlan::prepareCpuWeights() const
{
    std::call_once(prepared, [this] {
        const int nx = full.width() / std::gcd(source.width(), full.width());
        const int ny = full.height() / std::gcd(source.height(), full.height());
        if (nx > target.width() || ny > target.height())
            return;
        const auto count = qint64(nx) * ny;
        const auto taps = qint64(x.taps) * y.taps;
        // Bound storage to 2 MiB. Skip ratios with too little reuse.
        if (count > (1 << 20) / taps || count * 8 > qint64(target.width()) * target.height())
            return;

        // A rational scale repeats after one reduced denominator. Take
        // samples around the middle, and verify exact distances so clipped
        // edges or a different rounding phase always use the general path.
        const auto offsets = [](const EwaAxis &axis, int length, int period, int stride) {
            const int base = (length / period / 2) * period;
            std::vector<int> result(length, -1);
            for (int i = 0; i < length; ++i) {
                const int p = i % period;
                const auto *start = axis.row(i) + 1;
                if (std::equal(start, start + axis.taps, axis.row(base + p) + 1))
                    result[i] = p * stride;
            }
            return result;
        };
        try {
            columns = offsets(x, target.width(), nx, int(taps));
            rows = offsets(y, target.height(), ny, nx * int(taps));
            repeated.resize(size_t(count * taps));
        } catch (const std::bad_alloc &) {
            return;
        }
        auto *out = repeated.data();
        for (int j = 0; j < ny; ++j) {
            const auto *v = y.row((target.height() / ny / 2) * ny + j);
            for (int i = 0; i < nx; ++i) {
                const auto *h = x.row((target.width() / nx / 2) * nx + i);
                for (int dy = 1; dy <= y.taps; ++dy)
                    for (int dx = 1; dx <= x.taps; ++dx)
                        *out++ = int16_t(weights[std::min(steps, v[dy] + h[dx])]);
            }
        }
    });
}

std::shared_ptr<const EwaPlan> ewaPlan(QSize src, QSize dst, FilterMode mode, bool alpha, QRect window)
{
    // The rolling page cache often submits the same dimensions concurrently.
    // Publish immutable plans without holding the lock during preparation or use.
    static std::mutex gate;
    static std::shared_ptr<const EwaPlan> last;
    {
        std::lock_guard lock(gate);
        if (last && last->source == src && last->full == dst && last->mode == mode && last->alpha == alpha
                && last->target == window.size() && last->origin == window.topLeft())
            return last;
    }
    auto plan = std::make_shared<EwaPlan>(src, dst, mode, alpha, window);
    std::lock_guard lock(gate);
    last = plan;
    return plan;
}

namespace {
// An enlargement uses at most seven source rows. Convert each entering
// row once per worker block, then reuse it across overlapping ellipses.
void polarSigmoid(const EwaPlan &plan, const QImage &image, QImage &result)
{
    const auto &curve = sigmoidCurve();
    const int left = plan.x.row(0)[0];
    const int width = plan.x.row(plan.target.width() - 1)[0] + plan.x.taps - left;
    const int nx = plan.x.taps, ny = plan.y.taps;
    Q_ASSERT(ny <= 7 && nx <= 7);
    const auto count = workerCount(qint64(result.width()) * result.height());
    const auto samples = size_t(width) * ny;
    std::vector<QVector4D> storage(samples * count);
    auto *dest = result.bits();
    const auto stride = result.bytesPerLine();
    parallelRows(result.height(), 1, count, [&](unsigned worker, int begin, int end) {
        auto *ring = storage.data() + worker * samples;
        int loaded = 0;
        for (int y = begin; y < end; ++y) {
            const auto *v = plan.y.row(y);
            const QVector4D *rows[7];
            for (int j = 0; j < ny; ++j) {
                const int line = v[0] + j;
                auto *row = ring + size_t(line % ny) * width;
                rows[j] = row;
                if (line < loaded)
                    continue;
                const auto *src = reinterpret_cast<const QRgb *>(image.constScanLine(line)) + left;
                for (int x = 0; x < width; ++x) {
                    const auto p = src[x];
                    const float a = plan.alpha ? qAlpha(p) / 255.0f : 1.0f;
                    row[x] = {curve.input[qRed(p)] * a, curve.input[qGreen(p)] * a,
                              curve.input[qBlue(p)] * a, a};
                }
                loaded = line + 1;
            }
            auto *out = reinterpret_cast<QRgb *>(dest + y * stride);
            for (int x = 0; x < plan.target.width(); ++x) {
                const auto *h = plan.x.row(x);
                auto *block = plan.repeatedWeights(x, y);
                QVector4D sum;
                int total = 0;
                for (int j = 0; j < ny; ++j) {
                    const auto *pixels = rows[j] + (h[0] - left);
                    for (int i = 0; i < nx; ++i) {
                        const int w = block ? *block++ : plan.weights[std::min(EwaPlan::steps, v[j+1] + h[i+1])];
                        sum += pixels[i] * float(w);
                        total += w;
                    }
                }
                out[x] = curve.pack(sum.x(), sum.y(), sum.z(), sum.w(), float(total));
            }
        }
    });
}

template<bool alpha, typename Sum>
void polar(const EwaPlan &plan, const QImage &image, QImage &result)
{
    const auto *pixels = image.constBits();
    const auto srcStride = image.bytesPerLine();
    auto *dest = result.bits();
    const auto stride = result.bytesPerLine();
    const auto work = qint64(std::max(plan.source.width(), plan.target.width()))
                        * std::max(plan.source.height(), plan.target.height());
    const auto *lut = plan.weights.data();
#ifdef QV_PIXELROWS_AVX2
    const bool vectorize = plan.x.taps >= 4 && avx2Available();
#endif
    parallelRows(result.height(), 1, workerCount(work), [&](unsigned, int begin, int end) {
#ifdef QV_PIXELROWS_AVX2
        if (vectorize)
            return ewaRowsAvx2(plan, pixels, srcStride, dest, stride, begin, end);
#endif
        for (int y = begin; y < end; ++y) {
            const auto *v = plan.y.row(y);
            auto *out = reinterpret_cast<QRgb *>(dest + y * stride);
            for (int x = 0; x < plan.target.width(); ++x) {
                const auto *h = plan.x.row(x);
                auto *block = plan.repeatedWeights(x, y);
                Sum red = 0, green = 0, blue = 0, opacity = 0, weight = 0;
                for (int j = 0; j < plan.y.taps; ++j) {
                    const auto *row = reinterpret_cast<const QRgb *>(pixels + (v[0] + j) * srcStride) + h[0];
                    for (int i = 0; i < plan.x.taps; ++i) {
                        const int w = block ? *block++ : lut[std::min(EwaPlan::steps, v[j + 1] + h[i + 1])];
                        const QRgb p = row[i];
                        const Sum c = w * (alpha ? qAlpha(p) : 1);
                        weight += w;
                        if constexpr (alpha)
                            opacity += c;
                        red += qRed(p) * c;
                        green += qGreen(p) * c;
                        blue += qBlue(p) * c;
                    }
                }
                out[x] = ewaPixel<alpha>(red, green, blue, opacity, weight);
            }
        }
    });
}
}

QImage ewaScale(const QImage &image, QSize target, FilterMode mode, bool sigmoid, QRect window)
{
    if (window.isNull())
        window = QRect({}, target);
    if (window.isEmpty() || !QRect({}, target).contains(window))
        return {};
    QImage result(window.size(), image.format());
    if (result.isNull())
        return {};
    try {
        const auto plan = ewaPlan(image.size(), target, mode, image.hasAlphaChannel(), window);
        plan->prepareCpuWeights();
        if (sigmoid) {
            polarSigmoid(*plan, image, result);
        } else if (plan->alpha) {
            if (plan->wide)
                polar<true, int64_t>(*plan, image, result);
            else
                polar<true, int>(*plan, image, result);
        } else if (plan->wide) {
            polar<false, int64_t>(*plan, image, result);
        } else {
            polar<false, int>(*plan, image, result);
        }
    } catch (const std::bad_alloc &) {
        return {};
    }
    return result;
}
}
