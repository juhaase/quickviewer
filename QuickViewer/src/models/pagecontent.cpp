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
        // Start on frame zero when the page is added on the GUI thread.
        qm->start();
        QPixmap firstFrame = qm->currentPixmap();
        Image = firstFrame.toImage();
        BaseSize = ImportSize = firstFrame.size();
    }
}

PageContent::PageContent(ImageView *view, QGraphicsScene *scene, ImageContent image)
    : Ic(std::move(image))
    , part(Ic.wideImage() && qApp->profile().view.splitWide ? PageLayout::FirstHalf : PageLayout::Whole)
    , m_imageView(view)
    , Scene(scene)
{
    if (!scene)
        return; // Format preview.
    if (Ic.Image.isNull()) {
        auto *text = scene->addText(tr("NOT IMAGE FILE", "Error messages to be displayed on screen when image loading fails"));
        text->setDefaultTextColor(Qt::white);
        GrItem = text;
    } else {
        GrItem = new PagePixmapItem;
        scene->addItem(GrItem);
    }
}

PageContent::~PageContent()
{
    // Graphics items detach on destruction. ImageView owns the scene and
    // destroys the pages before the scene itself.
    delete GrItem;
    delete GText;
    delete GTextSurface;
}

PageLayout::Placement PageContent::setPageLayout(const PageLayout &layout, int index, int rotation)
{
    const auto source = Ic.Image.isNull() ? QSize() : Ic.BaseSize.isEmpty() ? Ic.Image.size() : Ic.BaseSize;
    const auto position = layout.place(source, index, rotation, part);
    DrawScale = position.scale;
    part = position.part;
    if (Ic.Image.isNull()) {
        GrItem->setPos(position.visible.topLeft());
        return position;
    }
    applyResize(rotation, position.full, layout.loupe > 1.0);
    // Keep a single raster for both halves without painting into the margins.
    auto *item = static_cast<PagePixmapItem *>(GrItem);
    item->pageClip = position.full == position.visible
        ? QRectF() : item->mapFromScene(QRectF(position.visible)).boundingRect();
    return position;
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
    const auto effect = !Ic.Movie.isNull() || loupe ? qvEnums::Bilinear : qApp->profile().shader.effect;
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
    if(m_retouchParams == params) {
        return m_retouched.isNull() ? Ic.Image : m_retouched;
    }
    Ic.ResizedImage = QImage();
    m_retouchParams = params;
    if(!params.isDefault()) {
        m_retouched = QLuminor::toLuminor(Ic.Image, params.Brightness, params.Contrast, params.Gamma);
        return m_retouched.isNull() ? Ic.Image : m_retouched;
    } else {
        m_retouched = QImage();
        return Ic.Image;
    }
#endif
}

void PageContent::resetSignage(QRect viewport, PageLayout::Alignment align)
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
    GText->setPos(align == PageLayout::Right ? viewport.right()-GText->boundingRect().width() : 0, 0);
//qDebug() << GText->pos() << Text;
    GText->setDefaultTextColor(Qt::green);
    GText->setZValue(1);
    QBrush brush(QColor::fromRgb(0, 0, 0, 0x80));
    GTextSurface = Scene->addRect(GText->boundingRect(), Qt::PenStyle::NoPen, brush);
    GTextSurface->setPos(GText->pos());
}

void PageContent::checkInitialize()
{
    if(initialized)
        return;
    if(!Ic.Movie.isNull()) {
        QMovie* movie = Ic.Movie.data();
        // QMovie already accounts for the frame delays and repeat count.
        connect(movie, &QMovie::frameChanged, this, [this, movie] {
            if (auto *item = dynamic_cast<QGraphicsPixmapItem *>(GrItem))
                item->setPixmap(movie->currentPixmap());
        });
    }
    initialized = true;
}
