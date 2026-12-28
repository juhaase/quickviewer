#pragma once

#include <atomic>

// Included only in the verification target. Count requests for the current
// page, excluding speculative reads of its neighbors.
namespace ViewerMetrics {
inline std::atomic<int> requests{0};
inline std::atomic<int> ready{0};

inline void recordPage(bool isReady)
{
    ++requests;
    if (isReady)
        ++ready;
}
}
