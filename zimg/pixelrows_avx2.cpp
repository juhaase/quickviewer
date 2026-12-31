#include "pixelrows.h"
#include <algorithm>
#include <immintrin.h>

namespace QZimg {
namespace {
__m256i load(const void *src)
{
    return _mm256_loadu_si256(static_cast<const __m256i *>(src));
}

void store(void *dest, __m256i data)
{
    _mm256_storeu_si256(static_cast<__m256i *>(dest), data);
}

struct Channels { __m256i r, g, b, a; };

Channels separate(const uint32_t *pixels)
{
    // Within each 128-bit lane, gather four bytes of each channel.
    const auto mask = _mm256_broadcastsi128_si256(
        _mm_setr_epi8(2, 6, 10, 14, 1, 5, 9, 13, 0, 4, 8, 12, 3, 7, 11, 15));
    const auto p0 = _mm256_shuffle_epi8(load(pixels), mask);
    const auto p1 = _mm256_shuffle_epi8(load(pixels + 8), mask);
    const auto p2 = _mm256_shuffle_epi8(load(pixels + 16), mask);
    const auto p3 = _mm256_shuffle_epi8(load(pixels + 24), mask);
    const auto rg0 = _mm256_unpacklo_epi32(p0, p1);
    const auto rg1 = _mm256_unpacklo_epi32(p2, p3);
    const auto ba0 = _mm256_unpackhi_epi32(p0, p1);
    const auto ba1 = _mm256_unpackhi_epi32(p2, p3);
    // Interleave the two lanes to restore scanline order.
    const auto reorder = [](__m256i v) {
        return _mm256_permutevar8x32_epi32(v, _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7));
    };
    return {reorder(_mm256_unpacklo_epi64(rg0, rg1)), reorder(_mm256_unpackhi_epi64(rg0, rg1)),
            reorder(_mm256_unpacklo_epi64(ba0, ba1)), reorder(_mm256_unpackhi_epi64(ba0, ba1))};
}

void unpack(const uint32_t *pixels, Planes<uint8_t> rgb, unsigned count)
{
    unsigned x = 0;
    for (; x + 32 <= count; x += 32) {
        const auto color = separate(pixels + x);
        store(rgb.red + x, color.r);
        store(rgb.green + x, color.g);
        store(rgb.blue + x, color.b);
    }
    portableRows.unpack(pixels + x, rgb.offset(x), count - x);
}

void pack(uint32_t *pixels, Planes<const uint8_t> rgb, unsigned count)
{
    const auto alpha = _mm256_set1_epi8(-1);
    unsigned x = 0;
    for (; x + 32 <= count; x += 32) {
        const auto r = load(rgb.red + x);
        const auto g = load(rgb.green + x);
        const auto b = load(rgb.blue + x);
        const auto bg0 = _mm256_unpacklo_epi8(b, g);
        const auto bg1 = _mm256_unpackhi_epi8(b, g);
        const auto ra0 = _mm256_unpacklo_epi8(r, alpha);
        const auto ra1 = _mm256_unpackhi_epi8(r, alpha);
        const auto a0 = _mm256_unpacklo_epi16(bg0, ra0);
        const auto a1 = _mm256_unpackhi_epi16(bg0, ra0);
        const auto a2 = _mm256_unpacklo_epi16(bg1, ra1);
        const auto a3 = _mm256_unpackhi_epi16(bg1, ra1);
        store(pixels + x,      _mm256_permute2x128_si256(a0, a1, 0x20));
        store(pixels + x + 8,  _mm256_permute2x128_si256(a2, a3, 0x20));
        store(pixels + x + 16, _mm256_permute2x128_si256(a0, a1, 0x31));
        store(pixels + x + 24, _mm256_permute2x128_si256(a2, a3, 0x31));
    }
    portableRows.pack(pixels + x, rgb.offset(x), count - x);
}

__m256i premultiply(__m128i color, __m256i alpha)
{
    // For p <= 255*255, q = ((p+1)*257) >> 16 equals floor(p/255).
    // With p = 255*q + r, (p+q)>>7 is exactly floor(2*p/255).
    const auto p = _mm256_mullo_epi16(_mm256_cvtepu8_epi16(color), alpha);
    const auto q = _mm256_mulhi_epu16(_mm256_add_epi16(p, _mm256_set1_epi16(1)), _mm256_set1_epi16(257));
    return _mm256_add_epi16(p, _mm256_srli_epi16(_mm256_add_epi16(p, q), 7));
}

void unpackAlpha(const uint32_t *pixels, Planes<uint16_t> rgb, uint8_t *alpha, unsigned count)
{
    unsigned x = 0;
    for (; x + 32 <= count; x += 32) {
        const auto color = separate(pixels + x);
        store(alpha + x, color.a);
        const auto low = _mm256_cvtepu8_epi16(_mm256_castsi256_si128(color.a));
        const auto high = _mm256_cvtepu8_epi16(_mm256_extracti128_si256(color.a, 1));
        const auto write = [=](uint16_t *plane, __m256i channel) {
            store(plane + x, premultiply(_mm256_castsi256_si128(channel), low));
            store(plane + x + 16, premultiply(_mm256_extracti128_si256(channel, 1), high));
        };
        write(rgb.red, color.r);
        write(rgb.green, color.g);
        write(rgb.blue, color.b);
    }
    portableRows.unpackAlpha(pixels + x, rgb.offset(x), alpha + x, count - x);
}

void packAlpha(uint32_t *pixels, Planes<const uint16_t> rgb, const uint8_t *alpha, unsigned count)
{
    unsigned x = 0;
    for (; x + 8 <= count; x += 8) {
        const auto a = _mm256_cvtepu8_epi32(_mm_loadl_epi64(reinterpret_cast<const __m128i *>(alpha + x)));
        const auto divisor = _mm256_cvtepi32_ps(_mm256_mullo_epi32(
            _mm256_max_epi32(a, _mm256_set1_epi32(1)), _mm256_set1_epi32(257)));
        const auto straight = [=](const uint16_t *plane) {
            // Both inputs are exact in float. Below 255, the distance of
            // any noninteger quotient to the next integer is at least
            // 1/65535, larger than one float step. Truncation is exact.
            const auto v = _mm_loadu_si128(reinterpret_cast<const __m128i *>(plane + x));
            const auto n = _mm256_mullo_epi32(_mm256_cvtepu16_epi32(v), _mm256_set1_epi32(255));
            const auto value = _mm256_cvttps_epi32(_mm256_div_ps(_mm256_cvtepi32_ps(n), divisor));
            return _mm256_min_epi32(value, _mm256_set1_epi32(255));
        };
        const auto ar = _mm256_or_si256(_mm256_slli_epi32(a, 24), _mm256_slli_epi32(straight(rgb.red), 16));
        const auto gb = _mm256_or_si256(_mm256_slli_epi32(straight(rgb.green), 8), straight(rgb.blue));
        store(pixels + x, _mm256_or_si256(ar, gb));
    }
    portableRows.packAlpha(pixels + x, rgb.offset(x), alpha + x, count - x);
}

int peakDifference(const uint32_t *a, const uint32_t *b, unsigned count)
{
    auto largest = _mm256_setzero_si256();
    unsigned x = 0;
    for (; x + 8 <= count; x += 8) {
        const auto l = load(a + x), r = load(b + x);
        const auto magnitude = _mm256_or_si256(_mm256_subs_epu8(l, r), _mm256_subs_epu8(r, l));
        largest = _mm256_max_epu8(largest, magnitude);
    }
    alignas(32) uint8_t lanes[32];
    store(lanes, _mm256_and_si256(largest, _mm256_set1_epi32(0xffffff)));
    return std::max(int(*std::max_element(lanes, lanes + 32)), portableRows.peakDifference(a + x, b + x, count - x));
}

void difference(uint32_t *out, const uint32_t *a, const uint32_t *b, unsigned count, const int *tone, bool half)
{
    const auto alpha = _mm256_set1_epi32(-16777216);
    const auto bias = _mm256_set1_epi8(-128);
    unsigned x = 0;
    for (; x + 8 <= count; x += 8) {
        const auto l = load(a + x), r = load(b + x);
        __m256i rgb;
        if (tone) {
            const auto mapped = [&]<int shift>() {
                const auto channel = [](__m256i pixels) {
                    return _mm256_and_si256(_mm256_srli_epi32(pixels, shift), _mm256_set1_epi32(255));
                };
                const auto delta = _mm256_sub_epi32(channel(r), channel(l));
                return _mm256_slli_epi32(_mm256_i32gather_epi32(tone, delta, 4), shift);
            };
            const auto rg = _mm256_or_si256(mapped.template operator()<16>(), mapped.template operator()<8>());
            rgb = _mm256_or_si256(rg, mapped.template operator()<0>());
        } else {
            // Only one signed half is nonzero per channel. Averaging with
            // zero rounds odd magnitudes away from zero, just like the scalar path.
            auto positive = _mm256_subs_epu8(r, l), negative = _mm256_subs_epu8(l, r);
            if (half) {
                positive = _mm256_avg_epu8(positive, _mm256_setzero_si256());
                negative = _mm256_avg_epu8(negative, _mm256_setzero_si256());
            }
            rgb = _mm256_subs_epu8(_mm256_adds_epu8(bias, positive), negative);
        }
        store(out + x, _mm256_or_si256(rgb, alpha));
    }
    portableRows.difference(out + x, a + x, b + x, count - x, tone, half);
}
}

extern constinit const PixelRows avx2Rows{unpack, pack, unpackAlpha, packAlpha, peakDifference, difference};
}
