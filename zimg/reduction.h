#pragma once

#include "qzimg.h"
#include <QThreadPool>
#include <exception>
#include <latch>
#include <memory>

namespace zimg::resize { class Filter; }

namespace QZimg {
std::unique_ptr<zimg::resize::Filter> kernel(FilterMode mode, unsigned src, unsigned dst);

// Both axes shrink. Use the same intermediate orientation as zimg so
// integer rounding happens in the same order on every backend.
inline bool verticalFirst(QSize src, QSize dst)
{
    if (dst.isEmpty() || src.width() <= dst.width() || src.height() <= dst.height())
        return false;
    const auto x = double(dst.width()) / src.width();
    const auto y = double(dst.height()) / src.height();
    return 2.0 + x >= 1.0 + y * 2.0;
}

// The two tap tables are independent. If the pool is full, build both
// inline. Never leave a worker using the caller's storage on failure.
inline void prepareAxes(auto vertical, auto horizontal)
{
    auto *pool = QThreadPool::globalInstance();
    std::latch done{1};
    std::exception_ptr error;
    if (pool->maxThreadCount() <= 1 || !pool->tryStart([&] {
        try {
            vertical();
        } catch (...) {
            error = std::current_exception();
        }
        done.count_down();
    })) {
        vertical();
        horizontal();
        return;
    }
    try {
        horizontal();
    } catch (...) {
        done.wait();
        throw;
    }
    done.wait();
    if (error)
        std::rethrow_exception(error);
}

QImage areaScale(const QImage &image, QSize target, QRect window = {});
QImage ewaScale(const QImage &image, QSize target, FilterMode mode, bool sigmoid = false, QRect window = {});
QImage parallelReduce(const QImage &image, QSize target, FilterMode mode, bool sigmoid = false);
}
