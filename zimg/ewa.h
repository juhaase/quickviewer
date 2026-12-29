#pragma once

#include "qzimg.h"
#include <memory>
#include <vector>

namespace QZimg {
// Each axis row contains its first image coordinate followed by squared
// distances. The radial lookup is shared by the CPU and compute shader.
struct EwaAxis {
    int taps;
    std::vector<int> rows;
    EwaAxis(int source, int target, double radius);
    const int *row(int i) const { return rows.data() + qsizetype(i) * (taps + 1); }
};

struct EwaPlan {
    static constexpr int steps = 16384;
    QSize source, target;
    FilterMode mode;
    bool alpha, wide;
    EwaAxis x, y;
    std::vector<int> weights;

    EwaPlan(QSize source, QSize target, FilterMode mode, bool alpha);
};

std::shared_ptr<const EwaPlan> ewaPlan(QSize source, QSize target, FilterMode mode, bool alpha);
}
