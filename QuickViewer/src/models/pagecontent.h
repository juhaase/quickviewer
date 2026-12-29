#ifndef PAGECONTENT_H
#define PAGECONTENT_H

#include <QtCore>
#include <QtWidgets>
#include <deque>

#include "exif.h"
#include "qvmovie.h"
#include "qv_init.h"

class ImageView;

struct ImageRetouch
{
    float Brightness;
    float Contrast;
    float Gamma;
    ImageRetouch(float brightness=0.0f, float contrast=1.0f, float gamma=1.0f)
        :Brightness(brightness), Contrast(contrast), Gamma(gamma){}
    bool isDefault() {
        return *this == ImageRetouch();
    }
    bool operator==(const ImageRetouch& rhs)
    {
        return Brightness == rhs.Brightness
                && Contrast == rhs.Contrast
                && Gamma == rhs.Gamma;
    }
};

/**
 * @brief The ImageContent struct
 * actual Image data and metadata
 */
struct ImageContent
{
public:
    /**
     * @brief Image is a pixmap of the image for viewing
     */
    QImage Image;
    /**
     * @brief ResizedImage is resized to actual view size from Image
     */
    QImage ResizedImage;
    /**
     * @brief Movie will be initialized when imageReader.supportsAnimation() == true
     */
    QvMovie Movie;
    /**
     * @brief BaseSize is original size of the image
     */
    QSize BaseSize;
    /**
     * @brief ImportSize is actual size of image for viewing
     */
    QSize ImportSize;
    /**
     * @brief Path is path of the image
     */
    QString Path;
    /**
     * @brief Info is Exif Information of the image(JPEG only)
     */
    easyexif::EXIFInfo Info;

    size_t FileLength;
    qvEnums::ShaderEffect ResizeMode;

    ImageContent():FileLength(0),ResizeMode(qvEnums::Bilinear){}
    ImageContent(QString path, size_t length):Path(path),FileLength(length),ResizeMode(qvEnums::Bilinear){}
    ImageContent(QImage image, QString path, QSize size, easyexif::EXIFInfo info, size_t length)
        : Image(image), BaseSize(size), ImportSize(image.size()), Path(path), Info(info), FileLength(length),ResizeMode(qvEnums::Bilinear) {}
    bool wideImage() const {return BaseSize.width() > BaseSize.height(); }
    void initialize();
    void resizeToFit(QSize viewport, qvEnums::ShaderEffect effect);
};

/**
 * @brief PageContent
 * contains the informations of a Page
 */
class PageContent : public QObject
{
    Q_OBJECT
public:
    enum PageAlign {
        PageCenter,
        PageLeft,
        PageRight
    };

    enum SeparationState {
        NoSeparated,
        FirstSeparated,
        SecondSeparated
    };

    ImageContent Ic;
    QGraphicsItem *GrItem = nullptr;
    QString Text;
    qreal DrawScale = 1.0;
    /**
     * @brief Notational scale
     */
    qreal NotationalScale = 1.0;
    SeparationState Separation = NoSeparated;

    PageContent() = default;
    PageContent(ImageView *view, QGraphicsScene *scene, ImageContent image);
    ~PageContent() override;

    QRect setPageLayout(QRect viewport, PageAlign align, qvEnums::FitMode fit,
                        qreal zoom, qreal loupe, int rotation);
    void resetSignage(QRect viewport, PageContent::PageAlign fitting);
signals:
    void resizeFinished();

private:
    void applyResize(int rotation, QRect full, bool loupe);
    QSize m_target;
    qint64 m_source = 0;
    qint64 m_displayed = 0;
    bool m_pending = false;
    bool m_resizeFailed = false;
    bool initialized = false;
    ImageView *m_imageView = nullptr;
    QGraphicsScene *Scene = nullptr;
    QGraphicsTextItem *GText = nullptr;
    QGraphicsRectItem *GTextSurface = nullptr;
    QFutureWatcher<QImage> generateWatcher;
    QImage m_retouched;
    ImageRetouch m_retouchParams;
    QImage &applyRetouched();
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
