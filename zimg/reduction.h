#pragma once

#include "qzimg.h"

namespace zimg::resize { class Filter; }

namespace QZimg {
const zimg::resize::Filter &kernel(FilterMode mode);

// Both axes shrink. Use the same intermediate orientation as zimg so
// integer rounding happens in the same order on every backend.
inline bool verticalFirst(QSize src, QSize dst)
{
    if (dst.isEmpty() || src.width() <= dst.width() || src.height() <= dst.height())
        return false;
    const auto x = double(dst.width()) / src.width();
    const auto y = double(dst.height()) / src.height();
    return 2.0 + x >= 1.0 + y * 2.0;
}

QImage parallelReduce(const QImage &image, QSize target, FilterMode mode);
}
