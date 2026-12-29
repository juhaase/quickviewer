#include <QtConcurrent>

#include "pagecontent.h"
#include "viewertrace.h"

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
        QV_TRACE(DrawPixmap);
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

class PageLabel final : public QGraphicsTextItem
{
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override
    {
        painter->fillRect(boundingRect(), QColor(0, 0, 0, 128));
        QGraphicsTextItem::paint(painter, option, widget);
    }
};
}

PageContent::PageContent(QGraphicsScene &scene, ImageContent image, PageLayout::Part part)
    : m_image(std::move(image)), m_part(part)
{
    if (m_image.pixels.isNull()) {
        auto error = std::make_unique<QGraphicsTextItem>(
                tr("NOT IMAGE FILE", "Error messages to be displayed on screen when image loading fails"));
        error->setDefaultTextColor(Qt::white);
        m_item = std::move(error);
    } else {
        m_item = std::make_unique<PagePixmapItem>();
        if (auto *movie = m_image.animation.data()) {
            // QMovie already accounts for the frame delays and repeat count.
            connect(movie, &QMovie::frameChanged, this, [item = pixmapItem(), movie] {
                item->setPixmap(movie->currentPixmap());
            });
        }
    }
    scene.addItem(m_item.get());
}

PageContent::~PageContent()
{
    if (m_pending)
        m_resizeWatcher.cancel();
}

bool PageContent::turnHalf(bool backward)
{
    if (m_part != (backward ? PageLayout::SecondHalf : PageLayout::FirstHalf))
        return false;
    m_part = backward ? PageLayout::FirstHalf : PageLayout::SecondHalf;
    return true;
}

PageLayout::Placement PageContent::setPageLayout(const PageLayout &layout, int index, int rotation,
                                                  qvEnums::ShaderEffect effect, const ImageRetouch &adjustments)
{
    const auto source = m_image.pixels.isNull() ? QSize() : m_image.originalSize.isEmpty() ? m_image.pixels.size() : m_image.originalSize;
    const auto position = layout.place(source, index, rotation, m_part);
    m_scale = position.scale;
    m_part = position.part;
    if (m_image.pixels.isNull()) {
        m_item->setPos(position.visible.topLeft());
        return position;
    }
    if (!m_image.animation.isNull() || layout.loupe > 1.0)
        effect = qvEnums::Bilinear;
    applyResize(rotation, position.full, effect, adjustments);
    // Keep a single raster for both halves without painting into the margins.
    auto *item = static_cast<PagePixmapItem *>(m_item.get());
    item->pageClip = position.full == position.visible
        ? QRectF() : item->mapFromScene(QRectF(position.visible)).boundingRect();
    return position;
}

void PageContent::applyResize(int rotation, QRect full, qvEnums::ShaderEffect effect,
                              const ImageRetouch &adjustments)
{
    const auto target = rotation % 180 ? full.size().transposed() : full.size();
    const bool cpu = effect < qvEnums::UsingFixedShader;
    const bool hybrid = effect > qvEnums::UsingCpuResizer && effect < qvEnums::UsingSomeShader;
    const QImage &source = applyRetouched(adjustments);
    auto &fitted = m_image.fitted;
    const FittedRaster::Key key{source.cacheKey(), target, effect};
    if (fitted.prepare(key) && source.size() != target) {
        // Keep the requested pixels visible while a large raster is
        // filtered. The existing watcher coalesces changes and rejects
        // stale completions by source, size and effect.
        const bool large = source.sizeInBytes() >= 8 * 1024 * 1024
                || qint64(target.width()) * target.height() >= 2 * 1024 * 1024;
        if (cpu && !large) {
            fitted.resize(source);
        } else if ((cpu || hybrid) && !m_pending) {
            // Coalesce changes while one worker is running. On completion a
            // fresh layout either consumes this raster or requests the latest.
            m_pending = true;
            connect(&m_resizeWatcher, &QFutureWatcher<QImage>::finished, this, [this, key] {
                m_pending = false;
                m_image.fitted.finish(key, m_resizeWatcher.result());
                emit resizeFinished();
            }, Qt::SingleShotConnection);
            m_resizeWatcher.setFuture(QtConcurrent::task([source, key] {
                return FittedRaster::scale(source, key);
            }).withPriority(1).spawn());
        }
    }

    auto *item = pixmapItem();
    const auto &raster = fitted.pixels().isNull() ? source : fitted.pixels();
    if (m_displayed != raster.cacheKey()) {
        QV_TRACE(ToPixmap);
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
        m_retouchParams = params;
        m_retouched = params.isDefault() ? QImage()
            : QLuminor::toLuminor(m_image.pixels, params.Brightness, params.Contrast, params.Gamma);
    }
    if (!m_retouched.isNull())
        return m_retouched;
#endif
    return m_image.pixels;
}

void PageContent::setSignage(const QString &text, QRect viewport, PageLayout::Alignment align)
{
    if (text.isEmpty()) {
        m_signage.reset();
        return;
    }
    if (!m_signage) {
        m_signage = std::make_unique<PageLabel>();
        m_signage->setDefaultTextColor(Qt::green);
        m_signage->setZValue(1);
        m_item->scene()->addItem(m_signage.get());
    }
    if (m_signage->toPlainText() != text)
        m_signage->setPlainText(text);
    const auto x = align == PageLayout::Right ? viewport.right() - m_signage->boundingRect().width()
                                             : viewport.left();
    m_signage->setPos(x, viewport.top());
}
