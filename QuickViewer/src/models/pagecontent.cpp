#include <QtConcurrent>

#include "pagecontent.h"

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

PageContent::PageContent(QGraphicsScene *scene, ImageContent image, bool splitWide)
    : Ic(std::move(image))
    , part(Ic.wideImage() && splitWide ? PageLayout::FirstHalf : PageLayout::Whole)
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

PageLayout::Placement PageContent::setPageLayout(const PageLayout &layout, int index, int rotation,
                                                  qvEnums::ShaderEffect effect, const ImageRetouch &adjustments)
{
    const auto source = Ic.Image.isNull() ? QSize() : Ic.BaseSize.isEmpty() ? Ic.Image.size() : Ic.BaseSize;
    const auto position = layout.place(source, index, rotation, part);
    DrawScale = position.scale;
    part = position.part;
    if (Ic.Image.isNull()) {
        GrItem->setPos(position.visible.topLeft());
        return position;
    }
    if (!Ic.Movie.isNull() || layout.loupe > 1.0)
        effect = qvEnums::Bilinear;
    applyResize(rotation, position.full, effect, adjustments);
    // Keep a single raster for both halves without painting into the margins.
    auto *item = static_cast<PagePixmapItem *>(GrItem);
    item->pageClip = position.full == position.visible
        ? QRectF() : item->mapFromScene(QRectF(position.visible)).boundingRect();
    return position;
}

void PageContent::applyResize(int rotation, QRect full, qvEnums::ShaderEffect effect,
                              const ImageRetouch &adjustments)
{
    checkInitialize();
    const auto target = rotation % 180 ? full.size().transposed() : full.size();
    const bool cpu = effect < qvEnums::UsingFixedShader;
    const bool hybrid = effect > qvEnums::UsingCpuResizer && effect < qvEnums::UsingSomeShader;
    const QImage &source = applyRetouched(adjustments);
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
            Ic.ResizedImage = ImageContent::scale(source, target, effect);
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
            generateWatcher.setFuture(QtConcurrent::run(ImageContent::scale, source, target, effect));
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

const QImage &PageContent::applyRetouched([[maybe_unused]] const ImageRetouch &params)
{
#ifdef QV_WITH_LUMINOR
    if (m_retouchParams != params) {
        Ic.ResizedImage = {};
        m_retouchParams = params;
        m_retouched = params.isDefault() ? QImage()
            : QLuminor::toLuminor(Ic.Image, params.Brightness, params.Contrast, params.Gamma);
    }
    if (!m_retouched.isNull())
        return m_retouched;
#endif
    return Ic.Image;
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
