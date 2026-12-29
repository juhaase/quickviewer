#pragma once

#include "qzimg.h"

namespace QZimg::gpu {
// Cold devices and busy contexts return immediately for CPU processing.
// A warm device can accept new EWA pages as well as resident sources.
QImage reduce(const QImage &image, QSize target, FilterMode mode);

struct Stats {
    QString adapter;
    quint64 uploads = 0;
    quint64 frames = 0;
    quint64 textureBytes = 0;
};
Stats stats();
}
