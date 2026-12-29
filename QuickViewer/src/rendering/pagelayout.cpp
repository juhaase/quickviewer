#include "pagelayout.h"
#include <algorithm>
#include <iterator>
#include <limits>

qreal PageLayout::zoomStep(qreal scale, bool increase)
{
    static constexpr qreal levels[] = {1.0/6, 0.2, 0.25, 1.0/3, 0.5, 0.75, 1, 1.5, 2, 3, 4, 6, 8};
    const auto first = std::begin(levels);
    const auto end = std::end(levels);
    if (increase) {
        const auto next = std::upper_bound(first, end, scale);
        return next == end ? levels[std::size(levels) - 1] : *next;
    }
    const auto next = std::lower_bound(first, end, scale);
    return next == first ? *first : *std::prev(next);
}

static QSize printSize(QSize page, QSizeF imageDpi, QSizeF screenPpi, qreal maxExtent)
{
    if (imageDpi.isEmpty() || screenPpi.isEmpty())
        return {};
    const QSizeF size(page.width() * screenPpi.width() / imageDpi.width(),
                      page.height() * screenPpi.height() / imageDpi.height());
    if (size.width() > 0 && size.width() <= maxExtent && size.height() > 0 && size.height() <= maxExtent)
        return size.toSize().expandedTo({1, 1});
    return {};
}

PageLayout::Placement PageLayout::place(QSize page, int index, int rotation, Part part, QSizeF imageDpi) const
{
    const auto align = !dual ? Center : (index == 0) == rightToLeft ? Right : Left;
    const int width = dual ? viewport.width() / 2 : viewport.width();
    const QPoint origin(align == Right ? width : 0, 0);
    if (page.isEmpty()) {
        const QRect placeholder(origin, QSize(100, 100));
        return {placeholder, placeholder, 1.0, align, Whole};
    }

    if (splitWide && page.width() > page.height()) {
        if (viewport.height() > viewport.width() && part == Whole)
            part = FirstHalf;
        else if (viewport.width() > viewport.height())
            part = Whole;
    }
    if (rotation % 180) {
        page.transpose();
        imageDpi.transpose();
    }
    const bool split = splitWide && viewport.height() > width && part != Whole;
    if (split)
        page.setWidth(qMax(1, page.width() / 2));

    const auto available = QSize(width, viewport.height()).expandedTo({1, 1});
    // Leave room for both halves, page offsets and the loupe in scene coordinates.
    const qreal maxExtent = std::numeric_limits<int>::max() / 4 / loupe;
    QSize size;
    bool unavailable = false;
    if (fit == qvEnums::NoFitting) {
        size = page * zoom;
    } else if (fit == qvEnums::FitToRealSize) {
        // Print size may require enlargement. Without physical units, show
        // one original image pixel per physical display pixel.
        size = printSize(page, imageDpi, screenPpi, maxExtent);
        unavailable = size.isEmpty();
        if (unavailable)
            size = page;
    } else {
        if (fit == qvEnums::FitToWidth) {
            const auto height = qreal(page.height()) * available.width() / page.width();
            size = {available.width(), qRound(qMin(maxExtent, height))};
        } else if (fit == qvEnums::FitToHeight) {
            const auto width = qreal(page.width()) * available.height() / page.height();
            size = {qRound(qMin(maxExtent, width)), available.height()};
        } else {
            size = page.scaled(available, Qt::KeepAspectRatio);
        }
        if (preventEnlargement && (size.width() > page.width() || size.height() > page.height()))
            size = page;
    }
    const auto scale = fit == qvEnums::NoFitting ? zoom : qreal(size.width()) / page.width();
    size = (size * loupe).expandedTo({1, 1});
    const int dx = available.width() - size.width();
    const int x = align == Right ? 0 : align == Left ? dx : qMax(0, dx / 2);
    // Keep 1:1 centering when Fit to Width is prevented from enlarging a small page.
    const bool topAligned = fit == qvEnums::FitToWidth && dx <= 0;
    const int y = topAligned ? 0 : qMax(0, (available.height() - size.height()) / 2);
    const QRect visible(origin + QPoint(x, y), size);
    QRect full = visible;
    if (split) {
        if ((part == FirstHalf) == rightToLeft)
            full.translate(-size.width(), 0);
        full.setWidth(2 * size.width());
    }
    return {visible, full, scale * loupe, align, part, unavailable};
}
