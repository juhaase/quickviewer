#ifndef PAGECONTENT_H
#define PAGECONTENT_H

#include <QtCore>
#include <QtWidgets>
#include <deque>
#include <memory>

#include "imagecontent.h"
#include "pagelayout.h"

struct ImageRetouch
{
    float Brightness = 0.0f;
    float Contrast = 1.0f;
    float Gamma = 1.0f;

    constexpr bool operator==(const ImageRetouch &) const = default;
    constexpr bool isDefault() const { return *this == ImageRetouch{}; }
};

// A displayed page owns its scene items and tracks pending presentation work.
class PageContent : public QObject
{
    Q_OBJECT
public:
    PageContent(QGraphicsScene &scene, ImageContent image, PageLayout::Part part = PageLayout::Whole);

    const ImageContent &image() const { return m_image; }
    qreal scale() const { return m_scale; }
    QRectF bounds() const { return m_item->sceneBoundingRect(); }
    void setCursor(const QCursor &cursor) { m_item->setCursor(cursor); }
    QGraphicsPixmapItem *pixmapItem() {
        return m_image.pixels.isNull() ? nullptr : static_cast<QGraphicsPixmapItem *>(m_item.get());
    }
    bool turnHalf(bool backward);

    PageLayout::Placement placement(const PageLayout &layout, int index, int rotation) const;
    bool prepareZoom(const PageLayout &layout, int index, int rotation,
                     RasterFilter filter, const ImageRetouch &adjustments);
    PageLayout::Placement setPageLayout(const PageLayout &layout, int index, int rotation,
                                        RasterFilter filter, const ImageRetouch &adjustments);
    void setSignage(const QString &text, QRect viewport, PageLayout::Alignment align);
signals:
    void resizeFinished();

private:
    // The view destroys its pages before the scene. Each item detaches itself.
    ImageContent m_image;
    PageLayout::Part m_part;
    qreal m_scale = 1.0;
    std::unique_ptr<QGraphicsItem> m_item;
    std::unique_ptr<QGraphicsTextItem> m_signage;
    bool prepareResize(const PageLayout &layout, int rotation, QSize target,
                       RasterFilter filter, const QImage &source);
    void applyResize(const PageLayout &layout, int rotation, QRect full,
                     RasterFilter filter, const ImageRetouch &adjustments);
    qint64 m_displayed = 0;
    bool m_pending = false;
    QFutureWatcher<QImage> m_resizeWatcher;
    QImage m_retouched;
    ImageRetouch m_retouchParams;
    const QImage &applyRetouched(const ImageRetouch &params);
};

// Inserting either half of a spread must preserve all existing QObject
// addresses, signal connections and pending resize watchers.
using DisplayPages = std::deque<PageContent>;

#endif // PAGECONTENT_H
