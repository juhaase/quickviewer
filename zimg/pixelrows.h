#pragma once

#include <cstdint>

// The viewer stores 0xAARRGGBB pixels. zimg works on individual planes.
// With alpha, color is premultiplied and widened to 16 bits before filtering.
namespace QZimg {
template<typename T>
struct Planes {
    T *red, *green, *blue;

    Planes offset(unsigned x) const noexcept { return {red + x, green + x, blue + x}; }
};

struct PixelRows {
    void (*unpack)(const uint32_t *, Planes<uint8_t>, unsigned);
    void (*pack)(uint32_t *, Planes<const uint8_t>, unsigned);
    void (*unpackAlpha)(const uint32_t *, Planes<uint16_t>, uint8_t *, unsigned);
    void (*packAlpha)(uint32_t *, Planes<const uint16_t>, const uint8_t *, unsigned);
    // Opaque RGB rows. A non-null tone table is offset for indices -255..255.
    int (*peakDifference)(const uint32_t *, const uint32_t *, unsigned);
    void (*difference)(uint32_t *, const uint32_t *, const uint32_t *, unsigned, const int *tone, bool half);
};

bool avx2Available() noexcept;
extern const PixelRows portableRows;
const PixelRows &pixelRows() noexcept;
}
