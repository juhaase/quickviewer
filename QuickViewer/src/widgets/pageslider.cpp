#include "pageslider.h"
#include <QProxyStyle>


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
}
