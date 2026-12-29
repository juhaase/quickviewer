#pragma once

#include <memory>
#include <utility>
#include "qv_init.h"
#include "qvmovie.h"

namespace easyexif { class EXIFInfo; }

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
    size_t FileLength = 0;
    qvEnums::ShaderEffect ResizeMode = qvEnums::Bilinear;

    ImageContent() = default;
    ImageContent(QString path, size_t length) : Path(std::move(path)), FileLength(length) {}
    ImageContent(QImage image, QString path, QSize size, size_t length,
                 std::shared_ptr<const easyexif::EXIFInfo> metadata = {})
        : Image(std::move(image)), BaseSize(size), ImportSize(Image.size()),
          Path(std::move(path)), FileLength(length), m_exif(std::move(metadata)) {}

    const easyexif::EXIFInfo &exif() const;
    bool wideImage() const { return BaseSize.width() > BaseSize.height(); }
    void startAnimation();
    void resizeToFit(QSize viewport, qvEnums::ShaderEffect effect);
    static QImage scale(const QImage &source, QSize target, qvEnums::ShaderEffect effect);

private:
    // The cache, visible spread and scene share one immutable metadata record.
    std::shared_ptr<const easyexif::EXIFInfo> m_exif;
};
