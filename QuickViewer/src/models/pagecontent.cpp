#include <QtConcurrent>

#include "pagecontent.h"
#include "qvapplication.h"
#include "qzimg.h"
#include "imageview.h"

#ifdef QV_WITH_LUMINOR
#  include "qluminor.h"
#endif

namespace {
class PagePixmapItem final : public QGraphicsPixmapItem
{
public:
    QRectF pageClip;

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override
    {
        if (pageClip.isEmpty()) {
            QGraphicsPixmapItem::paint(painter, option, widget);
            return;
        }
        painter->save();
        painter->setClipRect(pageClip, Qt::IntersectClip);
        QGraphicsPixmapItem::paint(painter, option, widget);
        painter->restore();
    }
};
}

void ImageContent::initialize()
{
    if(!Movie.isNull() && !Movie.data()) {
        Movie.load();
        QMovie* qm = Movie.data();
        qm->jumpToFrame(0);
        QPixmap firstFrame = qm->currentPixmap();
        Image = firstFrame.toImage();
        BaseSize = ImportSize = firstFrame.size();
    }
}

PageContent::PageContent(QObject* parent)
    : QObject(parent)
    , Ic()
    , GrItem(nullptr)
    , initialized(false)
    , GText(nullptr)
    , GTextSurface(nullptr)
    , Separation(NoSeparated)
    , m_imageView((ImageView*)parent)
{

}

PageContent::PageContent(QObject* parent, QGraphicsScene *s, ImageContent ic)
    : QObject(parent)
    , Scene(s)
    , Ic(ic)
    , GrItem(nullptr)
    , initialized(false)
    , GText(nullptr)
    , GTextSurface(nullptr)
    , Separation(Ic.wideImage() && qApp->SeparatePagesWhenWideImage() ? FirstSeparated : NoSeparated)
    , m_imageView((ImageView*)parent)
{
//    qDebug() << Ic.wideImage() << qApp->SeparatePagesWhenWideImage();
    if (Ic.Image.isNull()) {
        QGraphicsTextItem* gtext = s->addText(tr("NOT IMAGE FILE", "Error messages to be displayed on screen when image loading fails"));
        gtext->setDefaultTextColor(Qt::white);
        //qDebug() << gtext;
        GrItem = gtext;
        return;
    }
    if (s) {
        GrItem = new PagePixmapItem;
        s->addItem(GrItem);
    }
}

PageContent::PageContent(const PageContent &rhs)
    : QObject(rhs.parent())
    , Scene(rhs.Scene)
    , Ic(rhs.Ic)
//    , ResizedPage(rhs.ResizedPage)
    , GrItem(rhs.GrItem)
    , initialized(false)
    , GText(rhs.GText)
    , GTextSurface(rhs.GTextSurface)
    , DrawScale(rhs.DrawScale)
    , NotationalScale(rhs.NotationalScale)
    , Separation(rhs.Separation)
    , m_imageView(rhs.m_imageView)
{

}

PageContent &PageContent::operator=(const PageContent &rhs) {
    Scene = rhs.Scene;
    Ic = rhs.Ic;
//    ResizedPage = rhs.ResizedPage;
    GrItem = rhs.GrItem;
    GText  = rhs.GText;
    GTextSurface  = rhs.GTextSurface;
    m_displayed = m_source = 0;
    m_resizeFailed = false;
    DrawScale = rhs.DrawScale;
    NotationalScale = rhs.NotationalScale;
    Separation = rhs.Separation;
    m_imageView = rhs.m_imageView;
    return *this;
}

QRect PageContent::setPageLayout(QRect viewport, PageAlign align, qvEnums::FitMode fit,
                                 qreal zoom, qreal loupe, int rotation)
{
    if (Ic.Image.isNull()) {
        DrawScale = NotationalScale = 1.0;
        GrItem->setPos(viewport.topLeft());
        return QRect(viewport.topLeft(), QSize(100, 100));
    }

    // Work in original image pixels. Decoding at a lower resolution changes
    // the raster, never the zoom steps, rotation origin or scrollable area.
    QSize page = Ic.BaseSize.isEmpty() ? Ic.Image.size() : Ic.BaseSize;
    if (rotation % 180)
        page.transpose();
    const bool split = qApp->SeparatePagesWhenWideImage() && viewport.height() > viewport.width()
        && Separation != NoSeparated;
    if (split)
        page.setWidth(qMax(1, page.width() / 2));
    const auto available = viewport.size().expandedTo({1, 1});
    QSize size;
    if (fit == qvEnums::NoFitting) {
        size = page * zoom;
    } else {
        size = fit == qvEnums::FitToRect
            ? page.scaled(available, Qt::KeepAspectRatio)
            : QSize(available.width(), qRound(qreal(page.height()) * available.width() / page.width()));
        if (qApp->DontEnlargeSmallImagesOnFitting() && size.width() > page.width())
            size = page;
        zoom = qreal(size.width()) / page.width();
    }
    size = (size * loupe).expandedTo({1, 1});
    DrawScale = NotationalScale = zoom * loupe;
    const int dx = available.width() - size.width();
    const int x = align == PageRight ? 0 : align == PageLeft ? dx : qMax(0, dx / 2);
    const int y = fit == qvEnums::FitToWidth ? 0 : qMax(0, (available.height() - size.height()) / 2);
    QRect visible(viewport.topLeft() + QPoint(x, y), size);
    QRect full = visible;
    if (split) {
        if ((Separation == FirstSeparated) == qApp->RightSideBook())
            full.translate(-size.width(), 0);
        full.setWidth(2 * size.width());
    }
    applyResize(rotation, full, loupe > 1.0);
    // Keep a single raster for both halves without painting the other page
    // in the margins when the height constrains the fit.
    auto *item = static_cast<PagePixmapItem *>(GrItem);
    item->pageClip = split ? item->mapFromScene(QRectF(visible)).boundingRect() : QRectF();
    return visible;
}

static QZimg::FilterMode ShaderEffect2FilterMode(qvEnums::ShaderEffect effect)
{
    switch (effect) {
    case qvEnums::CpuBicubic: return QZimg::ResizeBicubic;
    case qvEnums::CpuSpline16: return QZimg::ResizeSpline16;
    case qvEnums::CpuSpline36: return QZimg::ResizeSpline36;
    case qvEnums::CpuLanczos3: return QZimg::ResizeLanczos3;
    case qvEnums::CpuLanczos4: return QZimg::ResizeLanczos4;
    case qvEnums::BilinearAndCpuBicubic: return QZimg::ResizeBicubic;
    case qvEnums::BilinearAndCpuSpline16: return QZimg::ResizeSpline16;
    case qvEnums::BilinearAndCpuSpline36: return QZimg::ResizeSpline36;
    case qvEnums::BilinearAndCpuLanczos: return QZimg::ResizeLanczos3;
    default:return QZimg::ResizeBicubic;
    }
}


void ImageContent::resizeToFit(QSize viewport, qvEnums::ShaderEffect effect)
{
    const auto target = BaseSize.scaled(viewport, Qt::KeepAspectRatio).expandedTo({1, 1});
    ResizeMode = effect;
    ResizedImage = QZimg::scaled(Image, target, Qt::IgnoreAspectRatio, ShaderEffect2FilterMode(effect));
}

void PageContent::applyResize(int rotation, QRect full, bool loupe)
{
    checkInitialize();
    const auto target = rotation % 180 ? full.size().transposed() : full.size();
    const auto effect = !Ic.Movie.isNull() || loupe ? qvEnums::Bilinear : qApp->Effect();
    const bool cpu = effect < qvEnums::UsingFixedShader;
    const bool hybrid = effect > qvEnums::UsingCpuResizer && effect < qvEnums::UsingSomeShader;
    const QImage &source = applyRetouched();
    const auto key = source.cacheKey();
    if (Ic.ResizeMode != effect || Ic.ResizedImage.size() != target)
        Ic.ResizedImage = {};
    if (Ic.ResizeMode != effect || m_target != target || m_source != key) {
        m_resizeFailed = false;
        Ic.ResizeMode = effect;
        m_target = target;
        m_source = key;
    }

    if (Ic.ResizedImage.isNull() && source.size() != target && !m_resizeFailed) {
        if (cpu) {
            Ic.ResizedImage = QZimg::scaled(source, target, Qt::IgnoreAspectRatio, ShaderEffect2FilterMode(effect));
            m_resizeFailed = Ic.ResizedImage.isNull();
        } else if (hybrid && !m_pending) {
            // Coalesce changes while one worker is running. On completion a
            // fresh layout either consumes this raster or requests the latest.
            m_pending = true;
            connect(&generateWatcher, &QFutureWatcher<QImage>::finished, this, [this, target, effect, key] {
                m_pending = false;
                if (m_target == target && Ic.ResizeMode == effect && m_source == key) {
                    Ic.ResizedImage = generateWatcher.result();
                    m_resizeFailed = Ic.ResizedImage.isNull();
                }
                emit resizeFinished();
            }, Qt::SingleShotConnection);
            generateWatcher.setFuture(QtConcurrent::run(QZimg::scaled, source, target,
                                                        Qt::IgnoreAspectRatio, ShaderEffect2FilterMode(effect)));
        }
    }

    auto *item = static_cast<QGraphicsPixmapItem *>(GrItem);
    const auto &raster = Ic.ResizedImage.isNull() ? source : Ic.ResizedImage;
    if (m_displayed != raster.cacheKey()) {
        item->setPixmap(QPixmap::fromImage(raster));
        m_displayed = raster.cacheKey();
    }
    const auto bounds = item->boundingRect();
    if (bounds.isEmpty())
        return;
    QTransform transform;
    transform.rotate(rotation);
    transform.scale(target.width() / bounds.width(), target.height() / bounds.height());
    item->setTransform(transform);
    item->setPos(full.topLeft() - transform.mapRect(bounds).topLeft());
}

QImage &PageContent::applyRetouched()
{
#ifndef QV_WITH_LUMINOR
    return Ic.Image;
#else
    auto params = m_imageView->brightness();
    if(Ic.RetouchParam == params) {
        return Ic.RetouchedImage.isNull() ? Ic.Image : Ic.RetouchedImage;
    }
    Ic.ResizedImage = QImage();
    Ic.RetouchParam = params;
    if(!params.isDefault()) {
        Ic.RetouchedImage = QLuminor::toLuminor(Ic.Image, params.Brightness, params.Contrast, params.Gamma);
        return Ic.RetouchedImage.isNull() ? Ic.Image : Ic.RetouchedImage;
    } else {
        Ic.RetouchedImage = QImage();
        return Ic.Image;
    }
#endif
}

void PageContent::resetSignage(QRect viewport, PageContent::PageAlign fitting)
{
    if(Text.isEmpty()) {
        if(GText) {
            Scene->removeItem(GText);
            delete GText;
            GText = nullptr;
            Scene->removeItem(GTextSurface);
            delete GTextSurface;
            GTextSurface = nullptr;
        }
        return;
    }
    if(GText)
        return;
    GText = Scene->addText(Text);
    GText->setPos(fitting == PageContent::PageRight ? viewport.right()-GText->boundingRect().width() : 0, 0);
//qDebug() << GText->pos() << Text;
    GText->setDefaultTextColor(Qt::green);
    GText->setZValue(1);
    QBrush brush(QColor::fromRgb(0, 0, 0, 0x80));
    GTextSurface = Scene->addRect(GText->boundingRect(), Qt::PenStyle::NoPen, brush);
    GTextSurface->setPos(GText->pos());
}

void PageContent::dispose()
{
    if(GrItem) {
        Scene->removeItem(GrItem);
        delete GrItem;
        GrItem = nullptr;
    }
    if(GText) {
        Scene->removeItem(GText);
        delete GText;
        GText = nullptr;
        Scene->removeItem(GTextSurface);
        delete GTextSurface;
        GTextSurface = nullptr;
    }
}

void PageContent::resetScene(QGraphicsScene *)
{

}

void PageContent::checkInitialize()
{
    if(initialized)
        return;
    if(!Ic.Movie.isNull()) {
        QMovie* movie = Ic.Movie.data();
        connect(movie, SIGNAL(finished()), SLOT(on_animateFinished_trigger()));
        connect(movie, SIGNAL(frameChanged(int)), SLOT(on_animateFrameChanged_trigger(int)));
        movie->start();
    }
    initialized = true;
}

void PageContent::on_animateFinished_trigger()
{
    QGraphicsPixmapItem *pi = dynamic_cast<QGraphicsPixmapItem *>(GrItem);
    QMovie* movie = Ic.Movie.data();
    movie->stop();
    movie->jumpToFrame(0);
    pi->setPixmap(movie->currentPixmap());
    movie->start();
}

void PageContent::on_animateFrameChanged_trigger(int frameNumber)
{
//    qDebug() << frameNumber;
    QGraphicsPixmapItem *pi = dynamic_cast<QGraphicsPixmapItem *>(GrItem);
    QMovie* movie = Ic.Movie.data();
    movie->jumpToFrame(frameNumber);
    pi->setPixmap(movie->currentPixmap());
}


void PageContent::on_brightnessChanged_trigger(ImageRetouch param)
{
#ifdef QV_WITH_LUMINOR
#endif
}

void PageContent::on_brightnessReset_trigger()
{
#ifdef QV_WITH_LUMINOR
#endif
}
