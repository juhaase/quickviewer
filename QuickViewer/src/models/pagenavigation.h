#pragma once

#include <algorithm>

// A snapshot of the first page and the pages displayed alongside it.
// Indices are zero-based. The widget's slider is one-based.
struct PageNavigation
{
    int first;
    int shown;
    int total;
    bool dual;
    bool coverAlone;
    bool wideAlone;

    bool canPairAt(int index) const {
        return dual && index >= 0 && index + 1 < total && !(index == 0 && coverAlone);
    }
    bool canAdvance() const { return next() < total; }
    bool canRetreat() const { return first > 0; }
    int next() const { return first + std::max(1, shown); }
    int sliderMaximum() const {
        // A final pair starts at the penultimate page.
        return shown == 2 && (total - first) % 2 == 0 ? total - 1 : total;
    }
    int jump(int delta) const {
        return std::clamp(first + delta, 0, std::max(0, total - 1));
    }
};
