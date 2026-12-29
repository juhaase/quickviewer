#pragma once

#include "qzimg.h"

namespace QZimg::gpu {
// Both paths receive a validated packed image. A null result requests
// the normal CPU implementation, including during device contention.
QImage reduce(const QImage &image, QSize target, FilterMode mode);

struct Stats {
    QString adapter;
    quint64 uploads = 0;
    quint64 frames = 0;
    quint64 textureBytes = 0;
};
Stats stats();
}
