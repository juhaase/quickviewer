#pragma once

#include <algorithm>
#include <ranges>
#include <span>

enum class Prefetch { Opening, Normal, Forward, Backward, Jump, Cover };

// Order matters for eviction. Capacity filters are relative to the selected
// page. The caller resolves the valid indices against the current listing.
inline auto prefetchOffsets(Prefetch mode, int capacity)
{
    static constexpr int normal[] = {0, 1, 2, 3, -1, -2, 4, 5, -3, -4, 6, 7, -5, -6};
    static constexpr int forward[] = {10, 11, 8, 9, 0, 1, 2, 3, 4, 5, 6, 7};
    static constexpr int backward[] = {-9, -10, -7, -8, 0, 1, -1, -2, -3, -4, -5, -6};
    static constexpr int jump[] = {0, 1, 10, 11, -10, -9, 20, 21, -20, 19};
    static constexpr int cover[] = {0, 1};
    std::span<const int> offsets;
    switch (mode) {
    case Prefetch::Opening:  offsets = std::span(normal).first<2>(); break;
    case Prefetch::Normal:   offsets = normal; break;
    case Prefetch::Forward:  offsets = forward; break;
    case Prefetch::Backward: offsets = backward; break;
    case Prefetch::Jump:     offsets = jump; break;
    case Prefetch::Cover:    offsets = cover; break;
    }
    return offsets | std::views::filter([=](int step) {
        if (mode == Prefetch::Forward)
            return step < capacity;
        if (mode == Prefetch::Backward)
            return step >= std::min(0, 2 - capacity);
        return true;
    }) | std::views::take(std::max(0, capacity));
}
