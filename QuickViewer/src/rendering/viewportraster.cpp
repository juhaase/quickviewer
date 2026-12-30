#include "viewportraster.h"
#include <QtConcurrent>
#include <QRegion>
#include <QColorSpace>
#include <algorithm>
#include <cstring>

namespace {
qint64 pixelsIn(QSize size)
{
    return qint64(size.width()) * size.height();
}

int margin(int length)
{
    return std::clamp(length / 8, 64, 384);
}

QRect padded(QSize target, QRect visible, int divisor)
{
    const int dx = margin(visible.width()) / divisor;
    const int dy = margin(visible.height()) / divisor;
    return visible.adjusted(-dx, -dy, dx, dy).intersected(QRect({}, target));
}

void copyRect(QImage &out, QPoint dest, const QImage &in, QRect rect)
{
    for (int y = 0; y < rect.height(); ++y)
        std::memcpy(out.scanLine(dest.y() + y) + 4 * dest.x(),
                    in.constScanLine(rect.y() + y) + 4 * rect.x(), size_t(rect.width()) * 4);
}
}

QRect ViewportRaster::initial(QSize target, QSize viewport, QPointF center)
{
    viewport = viewport.boundedTo(target);
    if (viewport.isEmpty() || pixelsIn(target) < 1024 * 1024)
        return {};
    // Keep full-frame caching when there is little work to save.
    const auto extent = (viewport + QSize(2 * margin(viewport.width()),
                                          2 * margin(viewport.height()))).boundedTo(target);
    if (pixelsIn(extent) * 2 > pixelsIn(target))
        return {};
    const int x = qBound(0, qRound(center.x() - viewport.width() / 2.0), target.width() - viewport.width());
    const int y = qBound(0, qRound(center.y() - viewport.height() / 2.0), target.height() - viewport.height());
    return padded(target, QRect({x, y}, viewport), 1);
}

ViewportRaster::ViewportRaster(QImage source, FittedRaster::Key key, QImage pixels)
    : m_source(std::move(source)), m_key(key), m_frame{key.window, std::move(pixels)}
{
    Q_ASSERT(m_frame.area.size() == m_frame.pixels.size());
}

ViewportRaster::~ViewportRaster()
{
    if (m_next.isRunning())
        m_next.cancel();
}

ViewportRaster::Frame ViewportRaster::extend(const QImage &source, FittedRaster::Key key,
                                             const Frame &previous, QRect area)
{
    const auto shared = previous.area.intersected(area);
    // For integer Box zooms, replicating pixels in parallel costs less
    // than allocating and copying most of the previous window.
    const bool repeat = key.effect == qvEnums::CpuArea && key.target.width() % source.width() == 0
                        && key.target.height() % source.height() == 0;
    if (repeat || shared.isEmpty() || pixelsIn(shared.size()) * 2 < pixelsIn(area.size())) {
        key.window = area;
        return {area, FittedRaster::scale(source, key)};
    }

    QImage result(area.size(), previous.pixels.format());
    if (result.isNull())
        return {};
    result.setColorSpace(previous.pixels.colorSpace());
    copyRect(result, shared.topLeft() - area.topLeft(), previous.pixels,
             shared.translated(-previous.area.topLeft()));
    const QRegion missing = QRegion(area).subtracted(QRegion(shared));
    for (const QRect &strip : missing) {
        key.window = strip;
        const auto patch = FittedRaster::scale(source, key);
        if (patch.size() != strip.size() || patch.format() != result.format())
            return {};
        copyRect(result, strip.topLeft() - area.topLeft(), patch, patch.rect());
    }
    return {area, std::move(result)};
}

bool ViewportRaster::cover(QRect visible)
{
    visible &= QRect({}, target());
    if (visible.isEmpty())
        return true;
    if (m_next.isValid() && m_next.isFinished()) {
        auto next = m_next.takeResult();
        if (!next.pixels.isNull() && next.area.contains(visible))
            m_frame = std::move(next);
    }
    if (!m_frame.area.contains(visible)) {
        // A fast jump can outrun speculative work. Complete the missing
        // strips before drawing any pixels at this position.
        if (m_next.isRunning())
            m_next.cancel();
        m_next = {};
        auto next = extend(m_source, m_key, m_frame, padded(target(), visible, 1));
        if (next.pixels.isNull())
            return false;
        m_frame = std::move(next);
    } else if (!m_next.isRunning() && !m_frame.area.contains(padded(target(), visible, 2))) {
        const auto area = padded(target(), visible, 1);
        m_next = QtConcurrent::task([source = m_source, key = m_key, frame = m_frame, area] {
            return extend(source, key, frame, area);
        }).withPriority(-1).spawn();
    }
    return true;
}
