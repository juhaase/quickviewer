#pragma once

#include "imagecontent.h"

// One continuous output window. Reuse its overlap and filter only missing
// strips. Paint either a complete view or the preview, never a partial tile.
class ViewportRaster
{
public:
    static QRect initial(QSize target, QSize viewport, QPointF center);
    ViewportRaster(QImage source, FittedRaster::Key key, QImage pixels);
    ~ViewportRaster();
    QSize target() const { return m_key.target; }
    QRect window() const { return m_frame.area; }
    const QImage &pixels() const { return m_frame.pixels; }
    bool cover(QRect visible);

private:
    struct Frame {
        QRect area;
        QImage pixels;
    };
    static Frame extend(const QImage &source, FittedRaster::Key key, const Frame &previous, QRect area);

    QImage m_source;
    FittedRaster::Key m_key;
    Frame m_frame;
    QFuture<Frame> m_next;
};
