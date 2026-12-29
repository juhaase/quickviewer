#pragma once

#include <QThreadPool>
#include <algorithm>
#include <atomic>
#include <latch>

namespace QZimg {
// Callers allocate all scratch storage before starting the workers. No
// worker may wait on another queued task in the same decoder thread pool.
inline unsigned workerCount(qint64 pixels)
{
    if (pixels < 128 * 1024)
        return 1;
    return std::clamp(QThreadPool::globalInstance()->maxThreadCount() / 2, 1, 8);
}

inline void parallelRows(unsigned height, unsigned lines, unsigned count, auto render)
{
    const unsigned groups = (height + lines - 1) / lines;
    count = std::min(groups, count);
    if (count <= 1) {
        render(0, 0, height);
        return;
    }
    const unsigned block = ((groups + count * 2 - 1) / (count * 2)) * lines;
    std::atomic_uint next{};
    std::latch done(count);
    const auto work = [&](unsigned n) {
        for (;;) {
            const unsigned start = next.fetch_add(block, std::memory_order_relaxed);
            if (start >= height)
                break;
            render(n, start, std::min(start + block, height));
        }
        done.count_down();
    };
    auto *pool = QThreadPool::globalInstance();
    for (unsigned n = 1; n < count; ++n) {
        try {
            if (pool->tryStart([&, n] { work(n); }))
                continue;
        } catch (const std::bad_alloc &) {
            // Complete the remaining work with the threads already running.
        }
        done.count_down();
    }
    work(0);
    done.wait();
}
}
