#include "tst_viewer.h"
#include "qzimg.h"

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace QZimg;

namespace {
// Direct double-precision references, independent of the quantized tables,
// integer spans and packed row processing used by the viewer.
double polarWeight(FilterMode filter, double distance)
{
    if (filter == ResizeEwaLanczosSharp) {
        const double x = distance / 0.9812505837223707;
        if (x >= 3.238315484166236)
            return 0;
        const auto jinc = [](double t) {
            const double a = t * std::numbers::pi;
            return a == 0 ? 1.0 : 2 * std::cyl_bessel_j(1, a) / a;
        };
        return jinc(x) * jinc(x * 1.2196698912665045 / 3.238315484166236);
    }
    const double b = filter == ResizeEwaMitchell ? 1.0 / 3 : 0.2620145123990142;
    const double c = filter == ResizeEwaMitchell ? 1.0 / 3 : 0.3689927438004929;
    if (distance < 1)
        return 1 - b / 3 + distance * distance
                * (-3 + 2*b + c + distance * (2 - 1.5*b - c));
    if (distance < 2)
        return std::pow(2 - distance, 2) * (b / 3 + c - distance * (b / 6 + c));
    return 0;
}

QRgb referenceSample(const QImage &image, QSize size, int x, int y, FilterMode mode)
{
    const double sx = double(image.width()) / size.width();
    const double sy = double(image.height()) / size.height();
    const auto overlap = [](int i, int out, double step) {
        return std::max(0.0, std::min(i + 1.0, (out + 1) * step) - std::max(double(i), out * step));
    };
    double weight = 0, opacity = 0, red = 0, green = 0, blue = 0;
    for (int j = 0; j < image.height(); ++j) {
        for (int i = 0; i < image.width(); ++i) {
            const double dx = (i + 0.5 - (x + 0.5) * sx) / std::max(1.0, sx);
            const double dy = (j + 0.5 - (y + 0.5) * sy) / std::max(1.0, sy);
            const double w = mode == ResizeArea ? overlap(i, x, sx) * overlap(j, y, sy)
                                                : polarWeight(mode, std::hypot(dx, dy));
            const QRgb p = image.pixel(i, j);
            weight += w;
            opacity += w * qAlpha(p);
            red += w * qAlpha(p) * qRed(p);
            green += w * qAlpha(p) * qGreen(p);
            blue += w * qAlpha(p) * qBlue(p);
        }
    }
    const auto channel = [](double value) { return qRound(std::clamp(value, 0.0, 255.0)); };
    const int alpha = channel(opacity / weight);
    return alpha ? qRgba(channel(red / opacity), channel(green / opacity), channel(blue / opacity), alpha) : 0;
}

// Evaluate an isolated impulse with a separate Magic pass followed by
// the seven-tap 2021 sharpen on the destination grid.
double magicImpulse(int input, int output, int x)
{
    if (input == output)
        return x == input / 2;
    constexpr int sharp[] = {-1, 6, -35, 204, -35, 6, -1};
    const double scale = double(input) / output;
    double sum = 0;
    for (int i = 0; i < 7; ++i) {
        const double offset = (x + i - 3 + 0.5) * scale - (input / 2 + 0.5);
        const double r = std::abs(offset) / std::max(1.0, scale);
        const double magic = r < 0.5 ? 0.75 - r * r : 0.5 * std::pow(std::max(0.0, 1.5 - r), 2);
        sum += sharp[i] * magic;
    }
    return sum / (144 * std::max(1.0, scale));
}
}

void ViewerTest::filterKernels()
{
    for (auto format : {QImage::Format_RGB32, QImage::Format_ARGB32}) {
        QImage pattern(15, 11, format);
        for (int y = 0; y < pattern.height(); ++y) {
            for (int x = 0; x < pattern.width(); ++x) {
                const int a = pattern.hasAlphaChannel() ? (23 * x + 17 * y) % 256 : 255;
                pattern.setPixel(x, y, qRgba(17 * x, 25 * y, (x + y) % 2 * 255, a));
            }
        }
        for (auto size : {QSize(8, 7), QSize(23, 19), QSize(19, 6), QSize(2, 1), QSize(1, 1), QSize(30, 22)}) {
            for (auto mode : {ResizeEwaLanczosSharp, ResizeEwaRobidouxSharp, ResizeEwaMitchell, ResizeArea}) {
                const auto scaledImage = scaled(pattern, size, Qt::IgnoreAspectRatio, mode);
                QCOMPARE(scaledImage.size(), size);
                for (int y = 0; y < size.height(); ++y) {
                    for (int x = 0; x < size.width(); ++x) {
                        auto got = qPremultiply(scaledImage.pixel(x, y));
                        auto ref = qPremultiply(referenceSample(pattern, size, x, y, mode));
                        for (auto shift : {0, 8, 16, 24}) {
                            const int diff = int((got >> shift) & 255) - int((ref >> shift) & 255);
                            QVERIFY2(std::abs(diff) <= (pattern.hasAlphaChannel() ? 2 : 1),
                                     qPrintable(QString("filter %1 at %2,%3 got %4 expected %5")
                                         .arg(int(mode)).arg(x).arg(y).arg(got, 8, 16).arg(ref, 8, 16)));
                        }
                    }
                }
            }
        }
    }

    QImage spot(41, 37, QImage::Format_RGB32);
    spot.fill(qRgb(96, 96, 96));
    spot.setPixel(20, 18, qRgb(224, 96, 96));
    for (auto size : {QSize(19, 17), QSize(67, 55), QSize(41, 63), QSize(114, 19)}) {
        const auto result = scaled(spot, size, Qt::IgnoreAspectRatio, ResizeMks2021);
        QCOMPARE(result.size(), size);
        for (int y = 0; y < size.height(); ++y) {
            for (int x = 0; x < size.width(); ++x) {
                const auto expected = 96 + 128 * magicImpulse(spot.width(), size.width(), x)
                                               * magicImpulse(spot.height(), size.height(), y);
                QVERIFY(std::abs(qRed(result.pixel(x, y)) - qRound(expected)) <= 1);
            }
        }
    }
}

void ViewerTest::sigmoidalUpscaling()
{
    QImage edge(16, 8, QImage::Format_RGB32);
    edge.setColorSpace(QColorSpace::SRgb);
    for (int y = 0; y < edge.height(); ++y)
        for (int x = 0; x < edge.width(); ++x)
            edge.setPixel(x, y, x < 8 ? qRgb(45, 210, 3) : qRgb(210, 45, 3));
    const QSize zoom(64, 32);
    for (auto mode : {ResizeLanczos3, ResizeEwaLanczosSharp, ResizeEwaRobidouxSharp, ResizeEwaMitchell}) {
        const auto plain = scaled(edge, zoom, Qt::IgnoreAspectRatio, mode);
        const auto curved = scaled(edge, zoom, Qt::IgnoreAspectRatio, mode, true);
        QCOMPARE(curved.size(), zoom);
        QCOMPARE(curved.colorSpace(), edge.colorSpace());
        QVERIFY(plain != curved);
        for (auto size : {QSize(1, 1), QSize(1, 7), QSize(5, 1)}) {
            QImage flat(size, QImage::Format_RGB32);
            flat.fill(qRgb(1, 47, 241));
            QImage expected(11, 13, flat.format());
            expected.fill(flat.pixel(0, 0));
            QCOMPARE(scaled(flat, expected.size(), Qt::IgnoreAspectRatio, mode, true), expected);
        }
        // Extrema of a 45 -> 210 edge in the 4x double-precision preview.
        int low = 255, high = 0;
        for (int x = 0; x < zoom.width(); ++x) {
            const auto p = curved.pixel(x, 16);
            low = std::min(low, qRed(p));
            high = std::max(high, qRed(p));
            QCOMPARE(qGreen(p), qRed(curved.pixel(63 - x, 16)));
            QCOMPARE(qBlue(p), 3);
        }
        const auto [expectedLow, expectedHigh] =
                mode == ResizeLanczos3 ? std::pair{18, 223}
              : mode == ResizeEwaLanczosSharp ? std::pair{17, 223}
              : mode == ResizeEwaMitchell ? std::pair{30, 218} : std::pair{25, 220};
        QVERIFY2(std::abs(low - expectedLow) <= 1 && std::abs(high - expectedHigh) <= 1,
                 qPrintable(QString("mode %1 range %2..%3").arg(mode).arg(low).arg(high)));
        for (QSize size : {edge.size(), QSize(8, 4), QSize(32, 4)})
            QCOMPARE(scaled(edge, size, Qt::IgnoreAspectRatio, mode, true),
                     scaled(edge, size, Qt::IgnoreAspectRatio, mode));

        QImage alpha(8, 7, QImage::Format_ARGB32);
        alpha.fill(qRgba(255, 0, 0, 0));
        alpha.setPixel(4, 3, qRgba(0, 7, 203, 121));
        const auto result = scaled(alpha, {27, 21}, Qt::IgnoreAspectRatio, mode, true);
        QCOMPARE(result.size(), QSize(27, 21));
        QVERIFY(qAlpha(result.pixel(15, 10)) > 80);
        for (int y = 0; y < result.height(); ++y) {
            for (int x = 0; x < result.width(); ++x) {
                const auto p = result.pixel(x, y);
                QCOMPARE(p, qAlpha(p) ? qRgba(0, 7, 203, qAlpha(p)) : 0u);
            }
        }
    }
    for (auto mode : {ResizeBicubic, ResizeSpline16, ResizeSpline36, ResizeMks2021, ResizeArea})
        QCOMPARE(scaled(edge, zoom, Qt::IgnoreAspectRatio, mode, true), scaled(edge, zoom, Qt::IgnoreAspectRatio, mode));
}

void ViewerTest::windowFilters()
{
    for (auto format : {QImage::Format_RGB32, QImage::Format_ARGB32}) {
        QImage pattern(114, 78, format);
        for (int y = 0; y < pattern.height(); ++y)
            for (int x = 0; x < pattern.width(); ++x)
                pattern.setPixel(x, y, qRgba(x * 47, y * 31, ((x + y) & 1) * 255,
                                            format == QImage::Format_RGB32 ? 255 : (x * 29 + y * 17) & 255));
        for (auto mode : {ResizeBicubic, ResizeArea, ResizeLanczos3, ResizeEwaLanczosSharp,
                          ResizeEwaRobidouxSharp, ResizeEwaMitchell, ResizeMks2021, ResizeSpline16, ResizeSpline36}) {
            for (QSize target : {pattern.size() * 1.5, pattern.size() * 3, pattern.size() * 8, QSize(403, 287)}) {
                if (!supportsWindow(pattern.size(), target, mode)) {
                    QVERIFY(!isEwa(mode) && target == QSize(403, 287));
                    continue;
                }
                const auto full = scaled(pattern, target, Qt::IgnoreAspectRatio, mode, true);
                QCOMPARE(full.size(), target);
                for (QRect region : {QRect(0, 0, 53, 41), QRect(37, 29, 61, 43), QRect(73, 21, 1, 66),
                                     QRect(target.width() - 69, target.height() - 44, 69, 44)}) {
                    const auto part = scaled(pattern, target, Qt::IgnoreAspectRatio, mode, true, region);
                    QVERIFY2(part == full.copy(region), qPrintable(QString("filter %1, format %2, width %3, left %4")
                             .arg(int(mode)).arg(int(format)).arg(target.width()).arg(region.x())));
                }
            }
        }
    }
}

void ViewerTest::filterEdges()
{
    for (auto mode : {ResizeMks2021, ResizeEwaLanczosSharp, ResizeEwaRobidouxSharp, ResizeEwaMitchell, ResizeArea}) {
        for (auto size : {QSize(1, 1), QSize(1, 7), QSize(5, 1), QSize(7, 9)}) {
            QImage flat(size, QImage::Format_ARGB32);
            flat.setColorSpace(QColorSpace::SRgb);
            flat.fill(qRgba(32, 127, 220, 151));
            QCOMPARE(scaled(flat, size, Qt::IgnoreAspectRatio, mode).cacheKey(), flat.cacheKey());
            QVERIFY(scaled(flat, {0, 5}, Qt::IgnoreAspectRatio, mode).isNull());
            for (auto dst : {QSize(1, 1), QSize(2, 1), QSize(9, 17), QSize(149, 2)}) {
                const auto result = scaled(flat, dst, Qt::IgnoreAspectRatio, mode);
                QCOMPARE(result.size(), dst);
                QCOMPARE(result.colorSpace(), flat.colorSpace());
                for (int y = 0; y < dst.height(); ++y) {
                    for (int x = 0; x < dst.width(); ++x) {
                        const auto pixel = result.pixel(x, y);
                        QCOMPARE(qAlpha(pixel), 151);
                        QVERIFY(std::abs(qRed(pixel) - 32) <= 1);
                        QVERIFY(std::abs(qGreen(pixel) - 127) <= 1);
                        QVERIFY(std::abs(qBlue(pixel) - 220) <= 1);
                    }
                }
            }
        }
        QImage edge(3, 1, QImage::Format_ARGB32);
        edge.fill(qRgba(255, 0, 0, 0));
        edge.setPixel(1, 0, qRgb(0, 0, 255));
        const auto result = scaled(edge, {11, 1}, Qt::IgnoreAspectRatio, mode);
        QCOMPARE(result.size(), QSize(11, 1));
        for (int x = 0; x < result.width(); ++x)
            QCOMPARE(qRed(qPremultiply(result.pixel(x, 0))), 0);
    }

    // The full premultiplied sum exceeds 32 bits for this footprint.
    QImage bright(257, 263, QImage::Format_ARGB32);
    bright.fill(Qt::white);
    const auto one = scaled(bright, {1, 1}, Qt::IgnoreAspectRatio, ResizeArea);
    QCOMPARE(one.pixel(0, 0), qRgb(255, 255, 255));

    QImage ramp(3, 1, QImage::Format_RGB32);
    ramp.setPixel(0, 0, qRgb(0, 0, 0));
    ramp.setPixel(1, 0, qRgb(120, 120, 120));
    ramp.setPixel(2, 0, qRgb(240, 240, 240));
    const auto box = scaled(ramp, {2, 1}, Qt::IgnoreAspectRatio, ResizeArea);
    QCOMPARE(qRed(box.pixel(0, 0)), 40);
    QCOMPARE(qRed(box.pixel(1, 0)), 200);
    const auto zoom = scaled(ramp, {6, 3}, Qt::IgnoreAspectRatio, ResizeArea);
    for (int y = 0; y < zoom.height(); ++y)
        for (int x = 0; x < zoom.width(); ++x)
            QCOMPARE(zoom.pixel(x, y), ramp.pixel(x / 2, 0));
}
