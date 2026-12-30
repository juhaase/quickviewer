#pragma once

#include "qzimg.h"

namespace QZimg::gpu {
// Full pages bypass cold or busy devices. Windows serialize their
// fills to keep identical sampling across overlapping regions.
QImage reduce(const QImage &image, QSize target, FilterMode mode, bool sigmoid = false, QRect window = {});

struct Stats {
    QString adapter;
    quint64 uploads = 0;
    quint64 frames = 0;
    quint64 textureBytes = 0;
};
Stats stats();
}
