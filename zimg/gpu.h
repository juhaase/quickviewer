#pragma once

#include "qzimg.h"

namespace QZimg::gpu {
// Only resident packed images are processed here. A null result requests
// the CPU while preparing a repeating source or handling contention.
QImage reduce(const QImage &image, QSize target, FilterMode mode);

struct Stats {
    QString adapter;
    quint64 uploads = 0;
    quint64 frames = 0;
    quint64 textureBytes = 0;
};
Stats stats();
}
