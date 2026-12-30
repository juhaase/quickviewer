#include "pageslider.h"
#include <QProxyStyle>
#include <QMouseEvent>
#include <QStyleOptionSlider>


class PageStyle final : public QProxyStyle {
public:
    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *returnData) const override
    {
        if (hint == QStyle::SH_Slider_AbsoluteSetButtons)
            return (Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
};


PageSlider::PageSlider(QWidget* parent)
    : QSlider(parent)
{
    // A proxy takes ownership of its base. Leave the shared application style alone.
    auto *pageStyle = new PageStyle;
    pageStyle->setParent(this);
    setStyle(pageStyle);
    setMouseTracking(true);
    m_hover.setSingleShot(true);
    m_hover.setInterval(130);
    connect(&m_hover, &QTimer::timeout, this, [this] {
        emit previewRequested(m_row, mapToGlobal(m_anchor));
    });
    connect(this, &QSlider::rangeChanged, this, &PageSlider::cancelPreview);
}

void PageSlider::cancelPreview()
{
    if (m_row >= 0) {
        m_hover.stop();
        m_row = -1;
        emit previewHidden();
    }
}

void PageSlider::mouseMoveEvent(QMouseEvent *event)
{
    QSlider::mouseMoveEvent(event);
    if (event->buttons() || !isEnabled())
        return cancelPreview();

    QStyleOptionSlider option;
    initStyleOption(&option);
    const auto rectFor = [&](QStyle::SubControl control) {
        return style()->subControlRect(QStyle::CC_Slider, &option, control, this);
    };
    const auto groove = rectFor(QStyle::SC_SliderGroove);
    const int handle = rectFor(QStyle::SC_SliderHandle).width();
    const int x = event->position().toPoint().x();
    const int row = QStyle::sliderValueFromPosition(minimum(), maximum(), x - groove.left() - handle / 2,
                                                    groove.width() - handle, option.upsideDown) - 1;
    m_anchor = {x, 0};
    if (row == m_row)
        return;
    cancelPreview();
    m_row = row;
    m_hover.start();
}

void PageSlider::mousePressEvent(QMouseEvent *event)
{
    cancelPreview();
    QSlider::mousePressEvent(event);
}

void PageSlider::leaveEvent(QEvent *event)
{
    cancelPreview();
    QSlider::leaveEvent(event);
}

void PageSlider::hideEvent(QHideEvent *event)
{
    cancelPreview();
    QSlider::hideEvent(event);
}
