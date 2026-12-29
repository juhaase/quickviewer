#pragma once

#include <QImage>

namespace QZimg {
enum FilterMode {
    ResizeBicubic = 1, // Preserve the filter IDs used by the rendering checks.
    ResizeSpline16,
    ResizeSpline36,
    ResizeLanczos3,
    ResizeLanczos4,
};

QImage toPackedImage(const QImage &src);
QImage scaled(const QImage &src, const QSize &size, Qt::AspectRatioMode aspectMode = Qt::IgnoreAspectRatio,
              FilterMode mode = ResizeBicubic);
}
