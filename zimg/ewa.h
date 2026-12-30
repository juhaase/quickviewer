#pragma once

#include "qzimg.h"
#include <algorithm>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace QZimg {
// Each axis row contains its first image coordinate followed by squared
// distances. The radial lookup is shared by the CPU and compute shader.
struct EwaAxis {
    int taps;
    std::vector<int> rows;
    EwaAxis(int source, int target, double radius, int first, int count);
    const int *row(int i) const { return rows.data() + qsizetype(i) * (taps + 1); }
};

inline double ewaFootprint(QSize src, QSize dst)
{
    return std::max(1.0, double(src.width()) / dst.width())
         * std::max(1.0, double(src.height()) / dst.height());
}

struct EwaPlan {
    // At most this many source pixels per output pixel for each
    // 8-bit channel times a signed weight in a 32-bit accumulator.
    static constexpr int maxByteArea = 128;
    static constexpr int steps = 16384;
    QSize source, target, full;
    QPoint origin;
    FilterMode mode;
    bool alpha, wide;
    EwaAxis x, y;
    std::vector<int> weights;

    EwaPlan(QSize source, QSize full, FilterMode mode, bool alpha, QRect window);
    void prepareCpuWeights() const;
    const int16_t *repeatedWeights(int i, int j) const
    {
        if (repeated.empty() || columns[i] < 0 || rows[j] < 0)
            return nullptr;
        return repeated.data() + columns[i] + rows[j];
    }

private:
    // Only the CPU needs this optional table. Publish once to all workers
    // using the same immutable dimensions, filter and source format.
    mutable std::once_flag prepared;
    mutable std::vector<int> columns, rows;
    mutable std::vector<int16_t> repeated;
};

// Renormalize the clipped ellipse at the boundary, unpremultiply once.
template<bool alpha, typename Sum>
QRgb ewaPixel(Sum red, Sum green, Sum blue, Sum opacity, Sum weight)
{
    const Sum divisor = alpha ? opacity : weight;
    if (divisor <= 0 || weight <= 0)
        return 0;
    const auto channel = [divisor](Sum n) {
        return int(std::clamp<Sum>((n + divisor / 2) / divisor, 0, 255));
    };
    const int a = alpha ? int(std::min<Sum>((opacity + weight / 2) / weight, 255)) : 255;
    return a ? qRgba(channel(red), channel(green), channel(blue), a) : 0;
}

void ewaRowsAvx2(const EwaPlan &plan, const uchar *src, qsizetype srcStride, uchar *dst, qsizetype dstStride,
                 int begin, int end);

std::shared_ptr<const EwaPlan> ewaPlan(QSize source, QSize full, FilterMode mode, bool alpha, QRect window);
}
