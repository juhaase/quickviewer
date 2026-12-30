#pragma once

#include <QRgb>
#include <algorithm>
#include <array>
#include <cmath>

namespace QZimg {
// Straight sRGB -> linear light -> inverse normalized sigmoid. Keep
// signed lobes in floating point until the final unpremultiply and pack.
struct Sigmoid {
    static constexpr int last = 16383;
    std::array<float, 256> input;
    std::array<uchar, last + 1> output;

    Sigmoid()
    {
        constexpr double midpoint = 0.5, slope = 6.5;
        const double low = 1 / (1 + std::exp(slope * midpoint));
        const double high = 1 / (1 + std::exp(slope * (midpoint - 1)));
        const auto inverse = [=](double byte) {
            const double x = byte / 255;
            const double linear = x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
            const double p = low + linear * (high - low);
            return midpoint + std::log(p / (1 - p)) / slope;
        };
        // Invert the monotone curve at byte boundaries. This tabulates
        // sigmoid + sRGB encoding with only 255 more evaluations.
        int first = 0;
        for (int i = 0; i <= 255; ++i) {
            input[i] = float(inverse(i));
            const int end = i == 255 ? last + 1 : int(std::ceil(inverse(i + 0.5) * last));
            std::fill(output.begin() + first, output.begin() + end, uchar(i));
            first = end;
        }
    }

    QRgb pack(float r, float g, float b, float a, float weight = 1) const
    {
        if (a <= 0 || weight <= 0)
            return 0;
        const int alpha = int(std::min(255.0f, a * 255 / weight + 0.5f));
        if (!alpha)
            return 0;
        const float scale = last / a;
        const auto channel = [&](float c) {
            return output[int(std::clamp(c * scale + 0.5f, 0.0f, float(last)))];
        };
        return qRgba(channel(r), channel(g), channel(b), alpha);
    }
};

inline const Sigmoid &sigmoidCurve()
{
    static const Sigmoid curve;
    return curve;
}
}
