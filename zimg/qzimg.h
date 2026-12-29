#pragma once

#include <QImage>

namespace QZimg {
enum FilterMode {
    ResizeBicubic = 1, // Preserve the filter IDs used by the rendering checks.
    ResizeSpline16,
    ResizeSpline36,
    ResizeLanczos3,
    ResizeMks2021 = 6, // 5 was Lanczos 4 in historical pixel checks.
    ResizeEwaLanczosSharp,
    ResizeEwaRobidouxSharp,
    ResizeArea,
};

constexpr bool isEwa(FilterMode mode)
{
    return mode == ResizeEwaLanczosSharp || mode == ResizeEwaRobidouxSharp;
}

QImage toPackedImage(const QImage &src);
QImage scaled(const QImage &src, const QSize &size, Qt::AspectRatioMode aspectMode = Qt::IgnoreAspectRatio,
              FilterMode mode = ResizeBicubic);
}
