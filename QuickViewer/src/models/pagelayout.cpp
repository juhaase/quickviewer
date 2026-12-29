#include "pagelayout.h"
#include <algorithm>
#include <iterator>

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

PageLayout::Placement PageLayout::place(QSize page, int index, int rotation, Part part) const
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
    if (rotation % 180)
        page.transpose();
    const bool split = splitWide && viewport.height() > width && part != Whole;
    if (split)
        page.setWidth(qMax(1, page.width() / 2));

    const auto available = QSize(width, viewport.height()).expandedTo({1, 1});
    qreal scale = zoom;
    QSize size;
    if (fit == qvEnums::NoFitting) {
        size = page * zoom;
    } else {
        size = fit == qvEnums::FitToRect
            ? page.scaled(available, Qt::KeepAspectRatio)
            : QSize(available.width(), qRound(qreal(page.height()) * available.width() / page.width()));
        if (preventEnlargement && size.width() > page.width())
            size = page;
        scale = qreal(size.width()) / page.width();
    }
    size = (size * loupe).expandedTo({1, 1});
    const int dx = available.width() - size.width();
    const int x = align == Right ? 0 : align == Left ? dx : qMax(0, dx / 2);
    const int y = fit == qvEnums::FitToWidth ? 0 : qMax(0, (available.height() - size.height()) / 2);
    const QRect visible(origin + QPoint(x, y), size);
    QRect full = visible;
    if (split) {
        if ((part == FirstHalf) == rightToLeft)
            full.translate(-size.width(), 0);
        full.setWidth(2 * size.width());
    }
    return {visible, full, scale * loupe, align, part};
}
