#include "reduction.h"

#include "parallelrows.h"
#include "pixelrows.h"
#include "common/cpuinfo.h"
#include "common/except.h"
#include "depth/depth.h"
#include "graph/image_filter.h"
#include "graph/image_buffer.h"
#include "resize/filter.h"
#include "resize/resize_impl.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <mutex>

namespace QZimg {
// The quadratic B-spline followed by Costella's seven Sharp 2021
// coefficients (eq. 35, https://johncostella.com/magic/mks.pdf).
// Sharpen on the output grid, including fractional enlargements.
class MagicKernelSharp final : public zimg::resize::Filter
{
    const double spacing;

    static double magic(double distance)
    {
        const double x = std::abs(distance);
        if (x <= 0.5)
            return 0.75 - x * x;
        if (x >= 1.5)
            return 0;
        return 0.5 * (1.5 - x) * (1.5 - x);
    }

public:
    MagicKernelSharp(unsigned input, unsigned output)
        : spacing(std::min(1.0, double(input) / output)) {}

    unsigned support() const override { return unsigned(std::ceil(1.5 + 3 * spacing)); }
    double operator()(double x) const override
    {
        const auto pair = [=](double offset) { return magic(x - offset) + magic(x + offset); };
        return (204 * magic(x) - 35 * pair(spacing) + 6 * pair(2 * spacing) - pair(3 * spacing)) / 144;
    }
};

std::unique_ptr<zimg::resize::Filter> kernel(FilterMode mode, unsigned src, unsigned dst)
{
    using namespace zimg::resize;
    switch (mode) {
    case ResizeSpline16: return std::make_unique<Spline16Filter>();
    case ResizeSpline36: return std::make_unique<Spline36Filter>();
    case ResizeLanczos3: return std::make_unique<LanczosFilter>(3);
    case ResizeMks2021:
        if (src == dst)
            return std::make_unique<PointFilter>();
        return std::make_unique<MagicKernelSharp>(src, dst);
    default: return std::make_unique<BicubicFilter>(1.0 / 3.0, 1.0 / 3.0);
    }
}

namespace {
using Filter = zimg::graph::ImageFilter;
using Buffer = zimg::graph::ImageBuffer<void>;
using zimg::PixelType;

// Use the actual zimg kernels over full-image coordinates. Splitting
// into independent crops would change edge samples and filter phases.
struct Plan {
    QSize source, target;
    FilterMode mode;
    std::unique_ptr<Filter> widen, vertical, horizontal, narrow;
    unsigned ring, lines;
    size_t scratch = 0;

    Plan(QSize src, QSize dst, FilterMode filter) : source(src), target(dst), mode(filter)
    {
#ifdef ZIMG_X86_AVX512
        constexpr auto cpu = zimg::CPUClass::AUTO_64B;
#else
        constexpr auto cpu = zimg::CPUClass::AUTO;
#endif
        // Match zimg's full-range BYTE to BYTE resize. Reinterpret the
        // endpoints as limited range to widen bytes exactly by shifting.
        const zimg::PixelFormat bytes{PixelType::BYTE, 8};
        const zimg::PixelFormat words{PixelType::WORD, 16};
        widen = zimg::depth::DepthConversion(src.width(), src.height())
                .set_pixel_in(bytes).set_pixel_out(words).set_cpu(cpu).create();
        narrow = zimg::depth::DepthConversion(dst.width(), dst.height())
                .set_pixel_in(words).set_pixel_out(bytes).set_cpu(cpu).create();
        const auto build = [&](bool across, int length, int resized) {
            const auto axis = kernel(filter, length, resized);
            return zimg::resize::ResizeImplBuilder(src.width(), across ? dst.height() : src.height(), PixelType::WORD)
                    .set_horizontal(across).set_filter(axis.get()).set_depth(16)
                    .set_dst_dim(resized).set_subwidth(length).set_cpu(cpu).create();
        };
        prepareAxes([&] { vertical = build(false, src.height(), dst.height()); },
                    [&] { horizontal = build(true, src.width(), dst.width()); });
        ring = std::bit_ceil(vertical->get_max_buffering());
        lines = horizontal->get_simultaneous_lines();
        for (auto *step : {widen.get(), vertical.get(), horizontal.get(), narrow.get()}) {
            if (step->get_flags().has_state || step->get_flags().entire_plane
                || step->get_context_size() > sizeof(unsigned)
                || (step != horizontal.get() && step->get_simultaneous_lines() != 1))
                throw zimg::error::InternalError("Expected independent row filters");
            scratch = std::max(scratch, step->get_tmp_size(0, step->get_image_attributes().width));
        }
    }

    size_t workspace() const
    {
        const auto src = (source.width() + 63) & ~63;
        const auto dst = (target.width() + 63) & ~63;
        return scratch + 3 * std::max(src, dst) + 8 * (size_t(src) * (ring + lines) + size_t(dst) * lines);
    }
};

// Each worker needs only the input taps and one group of output rows.
// Reuse the same aligned byte planes for unpacking and final packing.
class Rows {
    zimg::AlignedVector<uchar> storage;
    std::array<Buffer, 3> bytes;
    std::array<Buffer, 4> input, middle, output;
    void *temporary;
    const PixelRows &ops = pixelRows();

    void process(const Filter &filter, Buffer src, Buffer dst, unsigned row) const
    {
        const zimg::graph::ImageBuffer<const void> read{src};
        unsigned context = 0;
        filter.init_context(&context, 0);
        filter.process(&context, &read, &dst, temporary, row, 0, filter.get_image_attributes().width);
    }

    template<class T>
    static Planes<T> planes(const auto &set, unsigned y)
    {
        return {static_cast<T *>(set[0][y]), static_cast<T *>(set[1][y]), static_cast<T *>(set[2][y])};
    }

    void unpack(const Plan &plan, const uint32_t *pixels, unsigned row, bool alpha)
    {
        const auto width = plan.source.width();
        if (alpha) {
            ops.unpackAlpha(pixels, planes<uint16_t>(input, row), static_cast<uchar *>(bytes[0][0]), width);
            process(*plan.widen, bytes[0], input[3], row);
        } else {
            ops.unpack(pixels, planes<uchar>(bytes, 0), width);
            for (int p = 0; p < 3; ++p)
                process(*plan.widen, bytes[p], input[p], row);
        }
    }

    void pack(const Plan &plan, uint32_t *pixels, unsigned row, bool alpha)
    {
        const auto width = plan.target.width();
        if (alpha) {
            process(*plan.narrow, output[3], bytes[0], row);
            ops.packAlpha(pixels, planes<const uint16_t>(output, row), static_cast<uchar *>(bytes[0][0]), width);
        } else {
            for (int p = 0; p < 3; ++p)
                process(*plan.narrow, output[p], bytes[p], row);
            ops.pack(pixels, planes<const uchar>(bytes, 0), width);
        }
    }

public:
    void prepare(const Plan &plan)
    {
        storage.resize(plan.workspace());
        auto *ptr = storage.data();
        const auto assign = [&ptr](auto &set, int width, unsigned count, int depth) {
            const int stride = ((width + 63) & ~63) * depth;
            for (auto &row : set) {
                row = Buffer(ptr, stride, count - 1);
                ptr += stride * count;
            }
        };
        assign(bytes, std::max(plan.source.width(), plan.target.width()), 1, 1);
        assign(input, plan.source.width(), plan.ring, 2);
        assign(middle, plan.source.width(), plan.lines, 2);
        assign(output, plan.target.width(), plan.lines, 2);
        temporary = ptr;
    }

    void filter(const Plan &plan, const QImage &image, uchar *dest, qsizetype stride, unsigned start, unsigned end)
    {
        const bool alpha = image.hasAlphaChannel();
        unsigned loaded = 0;
        for (auto i = start; i < end; i += plan.lines) {
            const auto stop = std::min(i + plan.lines, end);
            for (auto y = i; y < stop; ++y) {
                const auto [top, bottom] = plan.vertical->get_required_row_range(y);
                for (loaded = std::max(loaded, top); loaded < bottom; ++loaded)
                    unpack(plan, reinterpret_cast<const uint32_t *>(image.constScanLine(loaded)), loaded, alpha);
                for (int p = 0; p < (alpha ? 4 : 3); ++p)
                    process(*plan.vertical, input[p], middle[p], y);
            }
            for (int p = 0; p < (alpha ? 4 : 3); ++p)
                process(*plan.horizontal, middle[p], output[p], i);
            for (auto y = i; y < stop; ++y)
                pack(plan, reinterpret_cast<uint32_t *>(dest + y * stride), y, alpha);
        }
    }
};

constexpr unsigned maxWorkers = 6;
struct Cache {
    std::mutex gate;
    std::unique_ptr<Plan> plan;
    std::array<Rows, maxWorkers> rows;
};
}

QImage parallelReduce(const QImage &image, QSize target, FilterMode mode)
{
    const auto src = image.size();
    const bool magic = mode == ResizeMks2021;
    if (target.isEmpty() || image.isNull() || isEwa(mode) || mode == ResizeArea)
        return {};
    if (!magic && (!verticalFirst(src, target) || src.width() > 8192 || src.height() > 16384
        || 16 * target.width() < src.width() || 16 * target.height() < src.height()))
        return {};
    // Reuse plans on the fast path. For a busy cache, MKS can build its
    // own plan while the original filters use their zimg graph fallback.
    static Cache shared;
    std::unique_lock lock(shared.gate, std::try_to_lock);
    if (!lock && !magic)
        return {};
    Cache local;
    Cache &cache = lock ? shared : local;
    const auto pixels = qint64(src.width()) * src.height() + qint64(target.width()) * target.height();
    unsigned count = lock ? std::min(maxWorkers, workerCount(pixels)) : 1;
    try {
        if (!cache.plan || cache.plan->source != src || cache.plan->target != target || cache.plan->mode != mode)
            cache.plan = std::make_unique<Plan>(src, target, mode);
        if (cache.plan->vertical->get_image_attributes().width != unsigned(src.width())
            || !std::has_single_bit(cache.plan->lines))
            return {};
        const auto bytes = cache.plan->workspace();
        if (bytes > 8 * 1024 * 1024) {
            if (!magic)
                return {};
            count = 1;
        }
        for (unsigned n = 0; n < count; ++n)
            cache.rows[n].prepare(*cache.plan);
    } catch (const zimg::error::Exception &) {
        return {};
    } catch (const std::bad_alloc &) {
        return {};
    }

    QImage result(target, image.format());
    if (result.isNull())
        return {};
    auto *dest = result.bits();
    const auto stride = result.bytesPerLine();
    parallelRows(target.height(), cache.plan->lines, count, [&](unsigned n, unsigned start, unsigned end) {
        cache.rows[n].filter(*cache.plan, image, dest, stride, start, end);
    });
    return result;
}
}
