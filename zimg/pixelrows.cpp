#include "pixelrows.h"
#include <algorithm>
#include <cstdlib>
#ifdef QV_PIXELROWS_AVX2
#include "common/x86/cpuinfo_x86.h"
#endif

namespace QZimg {
namespace {
void unpack(const uint32_t *pixels, Planes<uint8_t> rgb, unsigned count)
{
    for (unsigned x = 0; x < count; ++x) {
        const auto color = pixels[x];
        rgb.red[x] = uint8_t(color >> 16);
        rgb.green[x] = uint8_t(color >> 8);
        rgb.blue[x] = uint8_t(color);
    }
}

void pack(uint32_t *pixels, Planes<const uint8_t> rgb, unsigned count)
{
    for (unsigned x = 0; x < count; ++x)
        pixels[x] = 0xff000000u | (rgb.red[x] << 16) | (rgb.green[x] << 8) | rgb.blue[x];
}

void unpackAlpha(const uint32_t *pixels, Planes<uint16_t> rgb, uint8_t *alpha, unsigned count)
{
    for (unsigned x = 0; x < count; ++x) {
        const auto color = pixels[x];
        const auto a = uint8_t(color >> 24);
        const auto premultiply = [a](uint8_t channel) { return uint16_t(channel * a * 257u / 255u); };
        alpha[x] = a;
        rgb.red[x] = premultiply(uint8_t(color >> 16));
        rgb.green[x] = premultiply(uint8_t(color >> 8));
        rgb.blue[x] = premultiply(uint8_t(color));
    }
}

void packAlpha(uint32_t *pixels, Planes<const uint16_t> rgb, const uint8_t *alpha, unsigned count)
{
    for (unsigned x = 0; x < count; ++x) {
        // Alpha can round down independently. Saturate before narrowing.
        const auto a = unsigned(alpha[x]);
        const auto divisor = 257u * std::max(1u, a);
        const auto straight = [divisor](uint16_t channel) { return std::min(255u, channel * 255u / divisor); };
        pixels[x] = (a << 24) | (straight(rgb.red[x]) << 16) | (straight(rgb.green[x]) << 8) | straight(rgb.blue[x]);
    }
}

int peakDifference(const uint32_t *a, const uint32_t *b, unsigned count)
{
    int peak = 0;
    for (unsigned x = 0; x < count && peak < 255; ++x) {
        for (int shift : {0, 8, 16})
            peak = std::max(peak, std::abs(int(uint8_t(b[x] >> shift)) - int(uint8_t(a[x] >> shift))));
    }
    return peak;
}

void difference(uint32_t *out, const uint32_t *a, const uint32_t *b, unsigned count, const int *tone, bool half)
{
    for (unsigned x = 0; x < count; ++x) {
        const auto channel = [&](int shift) {
            const int d = int(uint8_t(b[x] >> shift)) - int(uint8_t(a[x] >> shift));
            const int v = tone ? tone[d] : std::clamp(128 + (half ? (d + (d < 0 ? -1 : 1)) / 2 : d), 0, 255);
            return uint32_t(v) << shift;
        };
        out[x] = 0xff000000u | channel(16) | channel(8) | channel(0);
    }
}
}

constinit const PixelRows portableRows{unpack, pack, unpackAlpha, packAlpha, peakDifference, difference};

bool avx2Available() noexcept
{
#ifdef QV_PIXELROWS_AVX2
    // The pinned zimg detector checks OS support for saving YMM state.
    static const bool available = zimg::query_x86_capabilities().avx2;
    return available;
#else
    return false;
#endif
}

const PixelRows &pixelRows() noexcept
{
#ifdef QV_PIXELROWS_AVX2
    extern const PixelRows avx2Rows;
    if (avx2Available())
        return avx2Rows;
#endif
    return portableRows;
}
}
