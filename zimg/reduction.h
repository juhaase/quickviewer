#pragma once

#include "qzimg.h"

namespace zimg::resize { class Filter; }

namespace QZimg {
const zimg::resize::Filter &kernel(FilterMode mode);

// Both axes shrink. Use the same intermediate orientation as zimg so
// integer rounding happens in the same order on every backend.
inline bool verticalFirst(QSize src, QSize dst)
{
    return !dst.isEmpty() && src.width() > dst.width() && src.height() > dst.height()
            && qint64(src.height()) * (src.width() + dst.width()) >= 2 * qint64(src.width()) * dst.height();
}

QImage parallelReduce(const QImage &image, QSize target, FilterMode mode);
}
