#include "ewa.h"

#include <immintrin.h>

namespace QZimg {
namespace {
// Process four contiguous source pixels without reading past a row. Interleave
// adjacent pixels so that one signed multiply-add handles two taps per channel.
template<bool alpha>
inline __m256i pairs(const QRgb *p)
{
    const auto src = _mm256_cvtepu8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i *>(p)));
    const auto interleave = _mm256_broadcastsi128_si256(
        _mm_setr_epi8(0, 1, 8, 9, 2, 3, 10, 11, 4, 5, 12, 13, 6, 7, 14, 15));
    auto bgra = _mm256_shuffle_epi8(src, interleave);
    if constexpr (!alpha) {
        // The fourth component accumulates the normalizing weight.
        return _mm256_blend_epi16(bgra, _mm256_set1_epi16(1), 0xc0);
    }
    const auto opacity = _mm256_blend_epi16(_mm256_shuffle_epi32(bgra, 0xff), _mm256_set1_epi16(1), 0xc0);
    // Exact 8 x 8-bit premultiplication fills an unsigned word. Bias RGB
    // into the signed range and restore it once after the whole ellipse.
    const auto bias = _mm256_blend_epi16(_mm256_set1_epi16(-32768), _mm256_setzero_si256(), 0xc0);
    return _mm256_xor_si256(_mm256_mullo_epi16(bgra, opacity), bias);
}

template<bool alpha, bool wide>
void filter(const EwaPlan &plan, const uchar *src, qsizetype srcStride, uchar *dst, qsizetype dstStride,
            int begin, int end)
{
    const auto *lut = plan.weights.data();
    const auto limit = _mm_set1_epi32(EwaPlan::steps);
    const int last = plan.x.taps - 4;
    // A short final group overlaps its predecessor. Ignore the shared taps.
    const auto tail = _mm_cmpgt_epi32(_mm_setr_epi32(1, 2, 3, 4), _mm_set1_epi32((-last) & 3));
    for (int y = begin; y < end; ++y) {
        const auto *v = plan.y.row(y);
        auto *out = reinterpret_cast<QRgb *>(dst + y * dstStride);
        for (int x = 0; x < plan.target.width(); ++x) {
            const auto *h = plan.x.row(x);
            auto *block = plan.repeatedWeights(x, y);
            auto acc = _mm256_setzero_si256();
            auto total = _mm_setzero_si128();
            auto total64 = _mm256_setzero_si256();
            for (int j = 0; j < plan.y.taps; ++j) {
                const auto *row = reinterpret_cast<const QRgb *>(src + (v[0] + j) * srcStride) + h[0];
                const auto dy = _mm_set1_epi32(v[j + 1]);
                const auto add = [&](int i, __m128i mask) {
                    __m128i w;
                    if (block) {
                        w = _mm_cvtepi16_epi32(_mm_loadl_epi64(reinterpret_cast<const __m128i *>(block + i)));
                    } else {
                        const auto dx = _mm_loadu_si128(reinterpret_cast<const __m128i *>(h + 1 + i));
                        const auto d2 = _mm_min_epi32(_mm_add_epi32(dx, dy), limit);
                        w = _mm_i32gather_epi32(lut, d2, 4);
                    }
                    w = _mm_and_si128(mask, w);
                    if constexpr (alpha && wide)
                        total64 = _mm256_add_epi64(total64, _mm256_cvtepi32_epi64(w));
                    else if constexpr (alpha)
                        total = _mm_add_epi32(total, w);
                    const auto packed = _mm256_broadcastsi128_si256(_mm_packs_epi32(w, w));
                    const auto weights = _mm256_permutevar8x32_epi32(packed,
                            _mm256_setr_epi32(0, 0, 0, 0, 1, 1, 1, 1));
                    const auto tap = _mm256_madd_epi16(pairs<alpha>(row + i), weights);
                    if constexpr (wide) {
                        // Four products fit in 32 signed bits per channel.
                        // Widen before accumulating a large filter footprint.
                        const auto sum = _mm_add_epi32(_mm256_castsi256_si128(tap), _mm256_extracti128_si256(tap, 1));
                        acc = _mm256_add_epi64(acc, _mm256_cvtepi32_epi64(sum));
                    } else {
                        acc = _mm256_add_epi32(acc, tap);
                    }
                };
                for (int i = 0; i < last; i += 4)
                    add(i, _mm_set1_epi32(-1));
                add(last, tail);
                if (block)
                    block += plan.x.taps;
            }
            if constexpr (wide) {
                alignas(32) int64_t channels[4];
                _mm256_store_si256(reinterpret_cast<__m256i *>(channels), acc);
                int64_t weight = channels[3];
                if constexpr (alpha) {
                    const auto t = _mm_add_epi64(_mm256_castsi256_si128(total64), _mm256_extracti128_si256(total64, 1));
                    _mm_storel_epi64(reinterpret_cast<__m128i *>(&weight), _mm_add_epi64(t, _mm_srli_si128(t, 8)));
                }
                const int64_t bias = alpha ? weight * 32768 : 0;
                out[x] = ewaPixel<alpha>(channels[2] + bias, channels[1] + bias, channels[0] + bias,
                                         channels[3], weight);
                continue;
            }
            auto sum = _mm_add_epi32(_mm256_castsi256_si128(acc), _mm256_extracti128_si256(acc, 1));
            const int a = _mm_extract_epi32(sum, 3);
            int weight = a;
            if constexpr (alpha) {
                total = _mm_add_epi32(total, _mm_srli_si128(total, 8));
                weight = _mm_cvtsi128_si32(_mm_add_epi32(total, _mm_srli_si128(total, 4)));
                sum = _mm_add_epi32(sum, _mm_set1_epi32(weight * 32768));
            }
            out[x] = ewaPixel<alpha>(_mm_extract_epi32(sum, 2), _mm_extract_epi32(sum, 1),
                                     _mm_cvtsi128_si32(sum), a, weight);
        }
    }
}
}

void ewaRowsAvx2(const EwaPlan &plan, const uchar *src, qsizetype srcStride, uchar *dst, qsizetype dstStride,
                 int begin, int end)
{
    const auto run = plan.wide ? (plan.alpha ? filter<true, true> : filter<false, true>)
                               : (plan.alpha ? filter<true, false> : filter<false, false>);
    run(plan, src, srcStride, dst, dstStride, begin, end);
}
}
