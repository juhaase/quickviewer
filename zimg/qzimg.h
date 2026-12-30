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
    ResizeEwaMitchell,
};

constexpr bool isEwa(FilterMode mode)
{
    return mode == ResizeEwaLanczosSharp || mode == ResizeEwaRobidouxSharp || mode == ResizeEwaMitchell;
}

constexpr bool usesSigmoid(FilterMode mode, QSize src, QSize dst)
{
    return (mode == ResizeLanczos3 || isEwa(mode)) && src != dst
            && dst.width() >= src.width() && dst.height() >= src.height();
}

QImage toPackedImage(const QImage &src);
QImage scaled(const QImage &src, const QSize &size, Qt::AspectRatioMode aspectMode = Qt::IgnoreAspectRatio,
              FilterMode mode = ResizeBicubic, bool sigmoid = false, QRect window = {});
bool supportsWindow(QSize source, QSize target, FilterMode mode);
}
