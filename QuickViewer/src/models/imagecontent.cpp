#include "imagecontent.h"
#include <QtConcurrent>
#include <QPainter>
#include "viewertrace.h"
#include "qzimg.h"

const easyexif::EXIFInfo &ImageContent::exif() const
{
    static const easyexif::EXIFInfo empty;
    return m_exif.valid() ? m_exif.get() : empty;
}

void ImageContent::startAnimation()
{
    if (animation.isNull() || animation.data())
        return;
    // The displayed copy starts on frame zero on the GUI thread.
    animation.load();
    auto *movie = animation.data();
    movie->start();
    pixels = movie->currentImage();
    originalSize = pixels.size();
}

static QZimg::FilterMode filterMode(qvEnums::ShaderEffect effect)
{
    switch (effect) {
    case qvEnums::CpuSpline16:
    case qvEnums::BilinearAndCpuSpline16: return QZimg::ResizeSpline16;
    case qvEnums::CpuSpline36:
    case qvEnums::BilinearAndCpuSpline36: return QZimg::ResizeSpline36;
    case qvEnums::CpuLanczos3:
    case qvEnums::BilinearAndCpuLanczos: return QZimg::ResizeLanczos3;
    case qvEnums::CpuMks2021: return QZimg::ResizeMks2021;
    case qvEnums::CpuEwaLanczosSharp: return QZimg::ResizeEwaLanczosSharp;
    case qvEnums::CpuEwaRobidouxSharp: return QZimg::ResizeEwaRobidouxSharp;
    case qvEnums::CpuEwaMitchell: return QZimg::ResizeEwaMitchell;
    case qvEnums::CpuArea: return QZimg::ResizeArea;
    default: return QZimg::ResizeBicubic;
    }
}

bool FittedRaster::Key::isEwa() const
{
    return QZimg::isEwa(filterMode(effect));
}

FittedRaster::Key FittedRaster::keyFor(const QImage &source, QSize target, RasterFilter filter, QRect window)
{
    // Keep an existing reduction or unrelated filter when the toggle changes.
    const bool useCurve = filter.effect == qvEnums::CpuEwaLanczosSharp || filter.sigmoid;
    const bool sigmoid = useCurve && QZimg::usesSigmoid(filterMode(filter.effect), source.size(), target);
    if (!window.isEmpty() && (filter.effect >= qvEnums::UsingFixedShader
            || !QZimg::supportsWindow(source.size(), target, filterMode(filter.effect))))
        window = {};
    return {source.cacheKey(), target, filter.effect, sigmoid, window};
}

// The cache and displayed page can share a fit, but never block on it.
// Drop queued work once the last interested copy has gone away.
struct FittedRaster::Work {
    explicit Work(QFuture<QImage> result) : job(std::move(result)) {}
    ~Work() { if (!job.isFinished()) job.cancel(); }
    QFuture<QImage> job;
};

QFuture<QImage> FittedRaster::request(const QImage &source, int priority)
{
    if (!m_work) {
        m_work = std::make_shared<Work>(QtConcurrent::task([source, key = m_key] {
            return scale(source, key);
        }).withPriority(priority).spawn());
    }
    return m_work->job;
}

qsizetype FittedRaster::bytes() const
{
    // Reserve room for a pending fit when trimming an inactive volume.
    const auto size = m_key.window.isEmpty() ? m_key.target : m_key.window.size();
    return m_work ? qsizetype(size.width()) * size.height() * 4 : m_pixels.sizeInBytes();
}

bool FittedRaster::prepare(Key key)
{
    if (m_key != key) {
        m_work.reset();
        m_key = key;
        m_pixels = {};
        m_failed = false;
    } else if (m_work && m_work->job.isFinished()) {
        finish(key, m_work->job.result());
    }
    return m_pixels.isNull() && !m_failed;
}

void FittedRaster::finish(Key key, QImage result)
{
    if (m_key != key)
        return;
    m_work.reset();
    m_failed = result.isNull();
    m_pixels = std::move(result);
}

QImage FittedRaster::scale(const QImage &source, Key key)
{
    QV_TRACE(ScalePage);
    Q_ASSERT(source.cacheKey() == key.source);
    if (key.effect == qvEnums::Bilinear) {
        // Use the raster painter's exact sampling convention. QImage::scaled
        // selects a different smoothing algorithm on reductions.
        QImage result(key.target, QImage::Format_RGB32);
        if (!result.isNull()) {
            QPainter painter(&result);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.scale(qreal(key.target.width()) / source.width(), qreal(key.target.height()) / source.height());
            painter.drawImage(0, 0, source);
        }
        return result;
    }
    return QZimg::scaled(source, key.target, Qt::IgnoreAspectRatio, filterMode(key.effect), key.sigmoid, key.window);
}

bool ImageContent::prefit(QSize viewport, RasterFilter filter)
{
    if (pixels.isNull() || viewport.isEmpty())
        return false;
    const auto target = originalSize.scaled(viewport, Qt::KeepAspectRatio).expandedTo({1, 1});
    // The speculative Qt path is only for opaque, unrotated reductions.
    // Keep originals for transparency, enlargement, movies and other fits.
    if (filter.effect == qvEnums::Bilinear
        && (pixels.format() != QImage::Format_RGB32 || !animation.isNull() || pixels.devicePixelRatio() != 1
            || target.width() >= pixels.width() || target.height() >= pixels.height()
            || qint64(target.width()) * target.height() > 4 * 1024 * 1024))
        return false;
    if (pixels.size() == target || !fitted.prepare(FittedRaster::keyFor(pixels, target, filter)) || fitted.pending())
        return false;
    fitted.request(pixels, -1);
    return true;
}
