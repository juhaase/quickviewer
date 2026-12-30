#pragma once

#include <QFuture>
#include <future>
#include <memory>
#include <utility>
#include "viewerprofile.h"
#include "qvmovie.h"
#include "exif.h"

// Resizing is reusable only for the same source pixels, dimensions and filter.
// A late worker may finish after a new request has replaced its key.
class FittedRaster
{
public:
    struct Key {
        qint64 source;
        QSize target;
        qvEnums::ShaderEffect effect;
        bool sigmoid = false;
        QRect window; // Empty for the whole raster. Coordinates are in target pixels.
        bool isEwa() const;
        bool operator==(const Key &) const = default;
    };

    const QImage &pixels() const { return m_pixels; }
    Key key() const { return m_key; }
    static Key keyFor(const QImage &source, QSize target, RasterFilter filter, QRect window = {});
    bool prepare(Key key);
    void finish(Key key, QImage result);
    void resize(const QImage &source) { finish(m_key, scale(source, m_key)); }
    static QImage scale(const QImage &source, Key key);
    bool pending() const { return bool(m_work); }
    QFuture<QImage> request(const QImage &source, int priority);
    qsizetype bytes() const;

private:
    struct Work;
    std::shared_ptr<Work> m_work;
    Key m_key{};
    QImage m_pixels;
    bool m_failed = false;
};

struct ImageContent
{
    using Metadata = std::shared_future<easyexif::EXIFInfo>;

    QImage pixels;
    FittedRaster fitted;
    QvMovie animation;
    QSize originalSize; // Dimensions before decoder-side scaling.
    QSizeF printDpi; // Same orientation and resolution as originalSize. Empty if untagged.
    QString path;
    size_t fileBytes = 0;

    ImageContent() = default;
    ImageContent(QString name, size_t length) : path(std::move(name)), fileBytes(length) {}
    ImageContent(QImage image, QString name, QSize size, size_t length,
                 Metadata metadata = {})
        : pixels(std::move(image)), originalSize(size), path(std::move(name)),
          fileBytes(length), m_exif(std::move(metadata)) {}

    const easyexif::EXIFInfo &exif() const;
    bool wideImage() const { return originalSize.width() > originalSize.height(); }
    void startAnimation();
    bool prefit(QSize viewport, RasterFilter filter);

private:
    Metadata m_exif;
};
