#include "imagecontent.h"
#include "qzimg.h"
#include "exif.h"

const easyexif::EXIFInfo &ImageContent::exif() const
{
    static const easyexif::EXIFInfo empty;
    return m_exif ? *m_exif : empty;
}

void ImageContent::startAnimation()
{
    if (Movie.isNull() || Movie.data())
        return;
    // The displayed copy starts on frame zero on the GUI thread.
    Movie.load();
    auto *movie = Movie.data();
    movie->start();
    Image = movie->currentImage();
    BaseSize = ImportSize = Image.size();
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

QImage ImageContent::scale(const QImage &source, QSize target, qvEnums::ShaderEffect effect)
{
    return QZimg::scaled(source, target, Qt::IgnoreAspectRatio, filterMode(effect));
}

void ImageContent::resizeToFit(QSize viewport, qvEnums::ShaderEffect effect)
{
    const auto target = BaseSize.scaled(viewport, Qt::KeepAspectRatio).expandedTo({1, 1});
    ResizeMode = effect;
    ResizedImage = scale(Image, target, effect);
}
