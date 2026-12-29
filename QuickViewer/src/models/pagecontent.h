#ifndef PAGECONTENT_H
#define PAGECONTENT_H

#include <QtCore>
#include <QtWidgets>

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
     * @brief RetouchedImage is another view with changed pixels from Image
     */
    QImage RetouchedImage;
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
    ImageRetouch RetouchParam;
    qvEnums::ShaderEffect ResizeMode;

    ImageContent():FileLength(0),ResizeMode(qvEnums::Bilinear){}
    ImageContent(QString path, size_t length):Path(path),FileLength(length),ResizeMode(qvEnums::Bilinear){}
    ImageContent(QImage image, QString path, QSize size, easyexif::EXIFInfo info, size_t length)
        : Image(image), BaseSize(size), ImportSize(image.size()), Path(path), Info(info), FileLength(length),ResizeMode(qvEnums::Bilinear) {}
    ImageContent(const ImageContent& rhs)
        : Image(rhs.Image)
        , ResizedImage(rhs.ResizedImage)
        , Movie(rhs.Movie)
        , BaseSize(rhs.BaseSize)
        , ImportSize(rhs.ImportSize)
        , Path(rhs.Path)
        , Info(rhs.Info)
        , FileLength(rhs.FileLength)
        , ResizeMode(rhs.ResizeMode)
    {}
    inline ImageContent& operator=(const ImageContent &rhs)
    {
        Image = rhs.Image;
        ResizedImage = rhs.ResizedImage;
        Movie = rhs.Movie;
        Path = rhs.Path;
        BaseSize = rhs.BaseSize;
        ImportSize = rhs.ImportSize;
        Info = rhs.Info;
        FileLength = rhs.FileLength;
        ResizeMode = rhs.ResizeMode;
        return *this;
    }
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
//    enum FitMode {
//        NoFitting,
//        FitToRect,
//        FitToWidth
//    };

    enum SeparationState {
        NoSeparated,
        FirstSeparated,
        SecondSeparated
    };

    QGraphicsScene *Scene = nullptr;
    ImageContent Ic;
    /**
     * @brief GrItem
     * Page image is used as a QGraphicsItem. it will be registed to the scene
     */
    QGraphicsItem* GrItem;
//    /**
//     * @brief Resized
//     * Store the image changed to the specified size (newsize)
//     */
//    QPixmap ResizedPage;
    QFutureWatcher<QImage> generateWatcher;
    /**
     * @brief GText is information as a text on fullscreen
     */
    QString Text;
    QGraphicsTextItem* GText;
    QGraphicsRectItem* GTextSurface;
    /**
     * @brief Actual drawing scale
     */
    qreal DrawScale = 1.0;
    /**
     * @brief Notational scale
     */
    qreal NotationalScale = 1.0;
    SeparationState Separation;

    PageContent(QObject* parent=nullptr);
    PageContent(QObject* parent, QGraphicsScene *s, ImageContent ic);
    PageContent(const PageContent& rhs);
    PageContent& operator=(const PageContent& rhs);

    QRect setPageLayout(QRect viewport, PageAlign align, qvEnums::FitMode fit,
                        qreal zoom, qreal loupe, int rotation);
    QImage& applyRetouched();
    void resetSignage(QRect viewport, PageContent::PageAlign fitting);
    void resetScene(QGraphicsScene* scene);
    void checkInitialize();
    void dispose();
signals:
    void resizeFinished();
public slots:
    void on_animateFrameChanged_trigger(int frameNumber);
    void on_animateFinished_trigger();
    void on_brightnessChanged_trigger(ImageRetouch param);
    void on_brightnessReset_trigger();

private:
    void applyResize(int rotation, QRect full, bool loupe);
    QSize m_target;
    qint64 m_source = 0;
    qint64 m_displayed = 0;
    bool m_pending = false;
    bool m_resizeFailed = false;
    bool initialized;
    ImageView* m_imageView;
};


class PageContentProtocol
{
public:
    virtual QVector<PageContent>* pages()=0;
};


#endif // PAGECONTENT_H
