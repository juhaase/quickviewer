#pragma once

#include <algorithm>
#include <array>
#include <ranges>
#include <span>

enum class Prefetch { Normal, Forward, Backward, Jump, Cover };

// A fresh folder can use both directional windows. Schedule nearby pages
// first and skip missing neighbors before counting against the cache limit.
inline auto prefetchOffsets(Prefetch mode, int capacity, int index = 0, int folderSize = 0)
{
    static constexpr int normal[] = {0, 1, 2, 3, -1, -2, 4, 5, -3, -4, 6, 7, -5, -6};
    static constexpr int forward[] = {10, 11, 8, 9, 0, 1, 2, 3, 4, 5, 6, 7};
    static constexpr int backward[] = {-9, -10, -7, -8, 0, 1, -1, -2, -3, -4, -5, -6};
    static constexpr int jump[] = {0, 1, 10, 11, -10, -9, 20, 21, -20, 19};
    static constexpr int cover[] = {0, 1};
    static constexpr int width = 1 + std::ranges::max(forward) - std::ranges::min(backward);
    static constexpr auto folder = [] {
        std::array<int, 2 * width - 1> steps{};
        for (int i = 1; i < width; ++i) {
            steps[2 * i - 1] = i;
            steps[2 * i] = -i;
        }
        return steps;
    }();
    std::span<const int> offsets;
    switch (mode) {
    case Prefetch::Normal:
        if (folderSize) {
            offsets = folder;
            capacity = std::min(capacity, width);
        } else {
            offsets = normal;
        }
        break;
    case Prefetch::Forward:  offsets = forward; break;
    case Prefetch::Backward: offsets = backward; break;
    case Prefetch::Jump:     offsets = jump; break;
    case Prefetch::Cover:    offsets = cover; break;
    }
    return offsets | std::views::filter([=](int step) {
        if (mode == Prefetch::Normal && folderSize)
            return step >= -index && step < folderSize - index;
        if (mode == Prefetch::Forward)
            return step < capacity;
        if (mode == Prefetch::Backward)
            return step >= std::min(0, 2 - capacity);
        return true;
    }) | std::views::take(std::max(0, capacity));
}
