#pragma once

#include <utility>
#include "exif.h"
#include "qv_init.h"
#include "qvmovie.h"

// Decoded source pixels and metadata. The fitted raster is reusable only
// for the same source, target dimensions and filter.
struct ImageContent
{
    QImage Image;
    QImage ResizedImage;
    QvMovie Movie;
    QSize BaseSize;   // Original dimensions, before decoder-side scaling.
    QSize ImportSize; // Actual decoded dimensions.
    QString Path;
    easyexif::EXIFInfo Info;
    size_t FileLength = 0;
    qvEnums::ShaderEffect ResizeMode = qvEnums::Bilinear;

    ImageContent() = default;
    ImageContent(QString path, size_t length) : Path(std::move(path)), FileLength(length) {}
    ImageContent(QImage image, QString path, QSize size, easyexif::EXIFInfo info, size_t length)
        : Image(std::move(image)), BaseSize(size), ImportSize(Image.size()),
          Path(std::move(path)), Info(std::move(info)), FileLength(length) {}

    bool wideImage() const { return BaseSize.width() > BaseSize.height(); }
    void startAnimation();
    void resizeToFit(QSize viewport, qvEnums::ShaderEffect effect);
    static QImage scale(const QImage &source, QSize target, qvEnums::ShaderEffect effect);
};
