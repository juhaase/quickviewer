#include "imagecontent.h"
#include <QtConcurrent>
#include "viewertrace.h"
#include "qzimg.h"
#include "exif.h"

const easyexif::EXIFInfo &ImageContent::exif() const
{
    static const easyexif::EXIFInfo empty;
    return m_exif ? *m_exif : empty;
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
    case qvEnums::CpuLanczos4: return QZimg::ResizeLanczos4;
    default: return QZimg::ResizeBicubic;
    }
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
    return m_work ? qsizetype(m_key.target.width()) * m_key.target.height() * 4 : m_pixels.sizeInBytes();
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
    return QZimg::scaled(source, key.target, Qt::IgnoreAspectRatio, filterMode(key.effect));
}

bool ImageContent::prefit(QSize viewport, qvEnums::ShaderEffect effect)
{
    if (pixels.isNull() || viewport.isEmpty())
        return false;
    const auto target = originalSize.scaled(viewport, Qt::KeepAspectRatio).expandedTo({1, 1});
    if (pixels.size() == target || !fitted.prepare({pixels.cacheKey(), target, effect}) || fitted.pending())
        return false;
    fitted.request(pixels, -1);
    return true;
}
