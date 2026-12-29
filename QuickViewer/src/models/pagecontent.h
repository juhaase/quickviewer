#ifndef PAGECONTENT_H
#define PAGECONTENT_H

#include <QtCore>
#include <QtWidgets>
#include <deque>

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
    ImageContent Ic;
    QGraphicsItem *GrItem = nullptr;
    QString Text;
    qreal DrawScale = 1.0;
    PageLayout::Part part = PageLayout::Whole;

    PageContent() = default;
    PageContent(QGraphicsScene *scene, ImageContent image, bool splitWide = false);
    ~PageContent() override;

    PageLayout::Placement setPageLayout(const PageLayout &layout, int index, int rotation,
                                        qvEnums::ShaderEffect effect, const ImageRetouch &adjustments);
    void resetSignage(QRect viewport, PageLayout::Alignment align);
signals:
    void resizeFinished();

private:
    void applyResize(int rotation, QRect full, qvEnums::ShaderEffect effect, const ImageRetouch &adjustments);
    QSize m_target;
    qint64 m_source = 0;
    qint64 m_displayed = 0;
    bool m_pending = false;
    bool m_resizeFailed = false;
    bool initialized = false;
    QGraphicsScene *Scene = nullptr;
    QGraphicsTextItem *GText = nullptr;
    QGraphicsRectItem *GTextSurface = nullptr;
    QFutureWatcher<QImage> generateWatcher;
    QImage m_retouched;
    ImageRetouch m_retouchParams;
    const QImage &applyRetouched(const ImageRetouch &params);
    void checkInitialize();
};

// Inserting either half of a spread must preserve all existing QObject
// addresses, signal connections and pending resize watchers.
using DisplayPages = std::deque<PageContent>;

class PageContentProtocol
{
public:
    virtual DisplayPages *pages() = 0;
};


#endif // PAGECONTENT_H
