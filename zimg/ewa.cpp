#include "ewa.h"
#include "parallelrows.h"
#include "reduction.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <numbers>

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

double robidouxSharp(double r)
{
    constexpr auto b = 6 / (13 + 7 * std::numbers::sqrt2);
    constexpr auto c = 7 / (2 + 12 * std::numbers::sqrt2);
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
                table[i] = robidouxSharp(2 * r);
        }
        return table;
    }();
    return samples;
}
}

EwaAxis::EwaAxis(int source, int target, double radius)
{
    const double scale = double(source) / target;
    const double extent = radius * std::max(1.0, scale);
    taps = int(std::min(double(source), std::ceil(2 * extent)));
    rows.resize(size_t(target) * (taps + 1));
    for (int i = 0; i < target; ++i) {
        const double center = (i + 0.5) * scale - 0.5;
        auto *row = rows.data() + size_t(i) * (taps + 1);
        row[0] = int(std::clamp(std::ceil(center - extent), 0.0, double(source - taps)));
        for (int j = 0; j < taps; ++j) {
            const auto t = (row[0] + j - center) / extent;
            row[j + 1] = qRound(std::min(1.0, t * t) * EwaPlan::steps);
        }
    }
}

EwaPlan::EwaPlan(QSize src, QSize dst, FilterMode filter, bool hasAlpha)
    : source(src), target(dst), mode(filter), alpha(hasAlpha),
      x(src.width(), dst.width(), radius(filter)), y(src.height(), dst.height(), radius(filter))
{
    // Keep extra headroom for signed lobes and premultiplied samples.
    // Large footprints use a wider CPU accumulator instead of losing precision.
    const double area = std::max(1.0, double(src.width()) / dst.width())
                      * std::max(1.0, double(src.height()) / dst.height());
    wide = area > (alpha ? 16 : 128);
    const double scale = alpha && !wide ? 8192 / area : 16384;
    const auto &table = filter == ResizeEwaLanczosSharp
            ? radialTable<ResizeEwaLanczosSharp>() : radialTable<ResizeEwaRobidouxSharp>();
    weights.resize(steps + 1);
    for (int i = 0; i <= steps; ++i)
        weights[i] = qRound(table[i] * scale);
}

std::shared_ptr<const EwaPlan> ewaPlan(QSize src, QSize dst, FilterMode mode, bool alpha)
{
    // The rolling page cache often submits the same dimensions concurrently.
    // Publish immutable plans without holding the lock during preparation or use.
    static std::mutex gate;
    static std::shared_ptr<const EwaPlan> last;
    {
        std::lock_guard lock(gate);
        if (last && last->source == src && last->target == dst && last->mode == mode && last->alpha == alpha)
            return last;
    }
    auto plan = std::make_shared<EwaPlan>(src, dst, mode, alpha);
    std::lock_guard lock(gate);
    last = plan;
    return plan;
}

namespace {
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
    parallelRows(result.height(), 1, workerCount(work), [&](unsigned, int begin, int end) {
        for (int y = begin; y < end; ++y) {
            const auto *v = plan.y.row(y);
            auto *out = reinterpret_cast<QRgb *>(dest + y * stride);
            for (int x = 0; x < plan.target.width(); ++x) {
                const auto *h = plan.x.row(x);
                Sum red = 0, green = 0, blue = 0, opacity = 0, weight = 0;
                for (int j = 0; j < plan.y.taps; ++j) {
                    const auto *row = reinterpret_cast<const QRgb *>(pixels + (v[0] + j) * srcStride) + h[0];
                    for (int i = 0; i < plan.x.taps; ++i) {
                        const int w = lut[std::min(EwaPlan::steps, v[j + 1] + h[i + 1])];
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
                // Renormalize the clipped ellipse at the image boundary.
                const Sum divisor = alpha ? opacity : weight;
                const auto channel = [divisor](Sum n) {
                    return int(std::clamp<Sum>((n + divisor / 2) / divisor, 0, 255));
                };
                const int a = alpha && weight > 0 ? int(std::clamp<Sum>((opacity + weight / 2) / weight, 0, 255)) : 255;
                out[x] = a && divisor > 0 ? qRgba(channel(red), channel(green), channel(blue), a) : 0;
            }
        }
    });
}
}

QImage ewaScale(const QImage &image, QSize target, FilterMode mode)
{
    QImage result(target, image.format());
    if (result.isNull())
        return {};
    try {
        const auto plan = ewaPlan(image.size(), target, mode, image.hasAlphaChannel());
        if (plan->alpha) {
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
