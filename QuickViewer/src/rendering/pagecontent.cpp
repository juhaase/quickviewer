#include "pagecontent.h"
#include "viewertrace.h"
#include "viewportraster.h"

#ifdef QV_WITH_LUMINOR
#  include "qluminor.h"
#endif

namespace {
class ComparisonPlaceholder final : public QGraphicsRectItem
{
public:
    explicit ComparisonPlaceholder(QString label) : m_label(std::move(label)) {
        setPen(Qt::NoPen);
    }

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override {
        if (m_label.isEmpty())
            return;
        painter->fillRect(rect(), QColor(32, 32, 32, 180));
        if (rect().width() < 4 || rect().height() < 4)
            return;
        painter->setPen(QPen(Qt::lightGray, 1, Qt::DashLine));
        painter->drawRect(rect().adjusted(1, 1, -1, -1));
        const auto font = painter->fontMetrics();
        if (font.height() + 8 < rect().height() && font.horizontalAdvance(m_label) + 8 < rect().width()) {
            painter->setPen(Qt::white);
            painter->drawText(rect(), Qt::AlignCenter, m_label);
        }
    }
private:
    QString m_label;
};

class PagePixmapItem final : public QGraphicsPixmapItem
{
public:
    QRectF pageClip;
    std::unique_ptr<ViewportRaster> window;
    qint64 seed = 0;

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override
    {
        QV_TRACE(DrawPixmap);
        if (window) {
            // The original pixmap defines the scene geometry. Draw the
            // complete filtered window in full-resolution output coordinates.
            painter->save();
            const auto target = window->target();
            const auto bounds = boundingRect();
            painter->scale(bounds.width() / target.width(), bounds.height() / target.height());
            const QRect viewport = widget ? widget->rect() : painter->viewport();
            const auto visible = painter->worldTransform().inverted().mapRect(QRectF(viewport)).toAlignedRect();
            const bool covered = window->cover(visible);
            if (covered)
                painter->drawImage(window->window().topLeft(), window->pixels());
            painter->restore();
            if (covered)
                return;
        }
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

PageContent::PageContent(QGraphicsScene &scene, ImageContent image, PageLayout::Part part, Empty empty)
    : m_image(std::move(image)), m_part(part)
{
    createItem(scene, empty);
}

void PageContent::updateComparisonPanel(const ImageContent &image, bool pending)
{
    const bool hadImage = !m_image.pixels.isNull();
    if (hadImage && m_image.pixels.cacheKey() == image.pixels.cacheKey())
        return;
    // Keep an existing pixmap item for a live save. The new source starts
    // with an empty fit, so any late resize for the old key is discarded.
    m_image = image;
    m_displayed = 0;
    if (hadImage && !m_image.pixels.isNull())
        return;
    if (!hadImage && pending && m_image.pixels.isNull())
        return;
    createItem(*m_item->scene(), pending ? Empty::Pending : Empty::Missing);
}

void PageContent::createItem(QGraphicsScene &scene, Empty empty)
{
    if (m_image.pixels.isNull() && empty != Empty::Error) {
        const auto label = empty == Empty::Pending ? QString()
                         : m_image.path.isEmpty() ? tr("No image") : tr("Cannot read image");
        m_item = std::make_unique<ComparisonPlaceholder>(label);
    } else if (m_image.pixels.isNull()) {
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

bool PageContent::turnHalf(bool backward)
{
    if (m_part != (backward ? PageLayout::SecondHalf : PageLayout::FirstHalf))
        return false;
    m_part = backward ? PageLayout::FirstHalf : PageLayout::SecondHalf;
    return true;
}

PageLayout::Placement PageContent::placement(const PageLayout &layout, int index, int rotation) const
{
    const auto source = m_image.pixels.isNull() ? QSize()
            : m_image.originalSize.isEmpty() ? m_image.pixels.size() : m_image.originalSize;
    return layout.place(source, index, rotation, m_part, m_image.printDpi);
}

PageLayout::Placement PageContent::setPageLayout(const PageLayout &layout, int index, int rotation,
                                                  RasterFilter filter, const ImageRetouch &adjustments)
{
    const auto position = placement(layout, index, rotation);
    m_scale = position.scale;
    m_part = position.part;
    if (m_image.pixels.isNull()) {
        if (layout.comparison)
            static_cast<ComparisonPlaceholder *>(m_item.get())->setRect(QRectF(QPointF(), position.visible.size()));
        m_item->setPos(position.visible.topLeft());
        return position;
    }
    // A very low print density or an extreme panorama can span many screens.
    // Let the scene draw just the visible source instead of filtering the entire raster.
    const bool hugeFit = (layout.fit == qvEnums::FitToRealSize || layout.fit == qvEnums::FitToHeight)
            && qint64(position.full.width()) * position.full.height() > 64 * 1024 * 1024;
    if (!m_image.animation.isNull() || layout.loupe > 1.0 || hugeFit)
        filter.effect = qvEnums::Bilinear;
    applyResize(layout, rotation, position.full, filter, adjustments);
    // Keep a single raster for both halves without painting into the margins.
    auto *item = static_cast<PagePixmapItem *>(m_item.get());
    item->pageClip = position.full == position.visible
        ? QRectF() : item->mapFromScene(QRectF(position.visible)).boundingRect();
    return position;
}

bool PageContent::prepareZoom(const PageLayout &layout, int index, int rotation,
                              RasterFilter filter, const ImageRetouch &adjustments)
{
    // Never hold back the first frame of a new page or an animation.
    if (!m_displayed || !m_image.animation.isNull())
        return true;
    const auto full = placement(layout, index, rotation).full;
    return prepareResize(layout, rotation, rotation % 180 ? full.size().transposed() : full.size(),
                         filter, applyRetouched(adjustments));
}

bool PageContent::prepareResize(const PageLayout &layout, int rotation, QSize target,
                                RasterFilter filter, const QImage &source)
{
    const auto effect = filter.effect;
    const bool cpu = effect < qvEnums::UsingFixedShader;
    const bool hybrid = effect > qvEnums::UsingCpuResizer && effect < qvEnums::UsingSomeShader;
    auto &fitted = m_image.fitted;
    QRect window;
    if (cpu && layout.fit == qvEnums::NoFitting && layout.zoom > 1 && !layout.dual && !layout.splitWide) {
        // A pan never changes the seed of an existing fit. The display
        // cache advances independently, including while a worker completes.
        const auto old = fitted.key();
        if (old.target == target && old.source == source.cacheKey() && old.effect == effect && !old.window.isEmpty()) {
            window = old.window;
        } else {
            auto focus = layout.focus;
            if (rotation % 360) {
                QTransform inverse;
                inverse.rotate(-rotation);
                focus = inverse.map(focus - QPointF(0.5, 0.5)) + QPointF(0.5, 0.5);
            }
            const auto viewport = rotation % 180 ? layout.viewport.transposed() : layout.viewport;
            const auto center = [&](qreal f, int length, int span) {
                return layout.cursorFocus ? f * (length - span) + span / 2.0 : f * length;
            };
            window = ViewportRaster::initial(target, viewport, {center(focus.x(), target.width(), viewport.width()),
                                                                center(focus.y(), target.height(), viewport.height())});
        }
    }
    const auto key = FittedRaster::keyFor(source, target, filter, window);
    if (fitted.prepare(key) && source.size() != target) {
        // Keep the requested pixels visible while a large raster is
        // filtered. The existing watcher coalesces changes and rejects
        // stale completions by source, size and effect.
        // A radial kernel visits the full ellipse, even at modest zoom.
        // Leave the event loop free while it works on a screen-sized page.
        const qint64 limit = (key.sigmoid || key.isEwa()) ? 64 * 1024 : 2 * 1024 * 1024;
        const bool large = source.sizeInBytes() >= 4 * limit || qint64(target.width()) * target.height() >= limit;
        if (cpu && !large && !fitted.pending()) {
            fitted.resize(source);
        } else if (cpu || hybrid) {
            if (m_pending)
                return false;
            // Coalesce changes while one worker is running. On completion a
            // fresh layout either consumes this raster or requests the latest.
            m_pending = true;
            connect(&m_resizeWatcher, &QFutureWatcher<QImage>::finished, this, [this, key] {
                m_pending = false;
                if (!m_resizeWatcher.isCanceled())
                    m_image.fitted.finish(key, m_resizeWatcher.result());
                emit resizeFinished();
            }, Qt::SingleShotConnection);
            m_resizeWatcher.setFuture(fitted.request(source, 1));
            return false;
        }
    }
    return true;
}

void PageContent::applyResize(const PageLayout &layout, int rotation, QRect full,
                              RasterFilter filter, const ImageRetouch &adjustments)
{
    const auto target = rotation % 180 ? full.size().transposed() : full.size();
    const auto effect = filter.effect;
    const QImage &source = applyRetouched(adjustments);
    prepareResize(layout, rotation, target, filter, source);
    const auto &fitted = m_image.fitted;
    auto *item = static_cast<PagePixmapItem *>(pixmapItem());
    const bool partial = !fitted.key().window.isEmpty() && !fitted.pixels().isNull();
    const qint64 seed = partial ? fitted.pixels().cacheKey() : 0;
    if (item->seed != seed) {
        item->window = partial ? std::make_unique<ViewportRaster>(source, fitted.key(), fitted.pixels()) : nullptr;
        item->seed = seed;
        item->update();
    }
    const bool rotatedQt = effect == qvEnums::Bilinear && rotation % 360;
    const auto &raster = partial || rotatedQt || fitted.pixels().isNull() ? source : fitted.pixels();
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
