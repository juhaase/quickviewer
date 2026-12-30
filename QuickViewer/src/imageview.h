#ifndef IMAGEVIEW_H
#define IMAGEVIEW_H

#include <QtCore>
#include <QtWidgets>

#include "volumemanager.h"
#include "exifdialog.h"
#include "models/pagemanager.h"
#include "rendering/shadermanager.h"
#include "rendering/pagecontent.h"

struct ViewerProfile;

class SavedPoint : public QPoint
{
public:
    void start(QPoint ptStart) {
        m_ptStart = ptStart;
        m_ptSaved = QPoint(x(),y());
    }
    void step(QPoint ptStep) {
//        qDebug("before: pt:(%d,%d) step:(%d,%d) start:(%d,%d)",
//               x(),y(),
//               ptStep.x(),ptStep.y(),
//               m_ptStart.x(),m_ptStart.y() );
        setX(m_ptSaved.x() + ptStep.x() - m_ptStart.x());
        setY(m_ptSaved.y() + ptStep.y() - m_ptStart.y());
//        qDebug("after:  pt:(%d,%d)", x(),y());
    }
    QPoint pt() const { return QPoint(x(), y()); }
    void reset() { setX(0);setY(0);}

private:
    QPoint m_ptStart;
    QPoint m_ptSaved;
};

/**
 * @brief The ImageView class
 * It provides to show 1 or 2 images once, using OpenGL.
 * It is made on QGraphicView, each images is used as QGraphicsItem
 */
class ImageView : public QGraphicsView
{
    Q_OBJECT
public:
    explicit ImageView(QWidget *parent = Q_NULLPTR);
    void setPageManager(PageManager* manager);
    Qt::AnchorPoint hoverState() const { return m_hoverState; }
    void skipRisizeEvent(bool skipped) { m_skipResizeEvent = skipped; }
    bool isSlideShow() const { return m_slideshowTimer != nullptr; }
    void toggleSlideShow();
    bool isFullscreen() { return m_isFullScreen; }
    void setWillFullscreen(bool fullscreen) { m_isFullScreen = fullscreen; }
    void resetBackgroundColor();
    void resetViewportFactors();
    bool printSizeUnavailable() const { return m_printSizeUnavailable; }
    void scrollOnLoupeMode();
    void scrollOnZoomMode();
    bool isScrollMode() const { return m_scrollMode; }
    bool scrollsManually() const;
    bool isLoupeActive() const { return m_loupeEnable; }
    const DisplayPages &pages() const { return m_pages; }
    ImageRetouch brightness() { return m_retouchParams; }
    void setCursor(const QCursor& cursor);

signals:
    /**
     * @brief anchorHovered a signal when the mouse moved to one of 4 edges on this widget
     */
    void anchorHovered(Qt::AnchorPoint anchor) const;
    void viewportChanged(QWidget *viewport);

    void fittingChanged(bool enabled) const;
    void scrollModeChanged(bool scrolling) const;
    void zoomingChanged() const;
    void slideShowStarted() const;
    void slideShowStopped() const;

protected:
    void setupViewport(QWidget *widget) override;
    void paintEvent(QPaintEvent *event) override;
    void drawBackground(QPainter *painter, const QRectF &rect) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

public slots:
    void addImage(ImageContent image, bool append = true);
    void clearImages();
    void readyForPaint();

    // Navigation
    void on_nextPage_triggered() { turnPage(PageManager::Forward, false); }
    void on_prevPage_triggered() { turnPage(PageManager::Backward, false); }
    void onActionNextPageOrVolume_triggered() { turnPage(PageManager::Forward, true); }
    void onActionPrevPageOrVolume_triggered() { turnPage(PageManager::Backward, true); }
    void on_fastForwardPage_triggered();
    void on_fastBackwardPage_triggered();
    void on_firstPage_triggered();
    void on_lastPage_triggered();
    void on_nextOnlyOnePage_triggered();
    void on_prevOnlyOnePage_triggered();
    void on_rotatePage_triggered();
    void on_showSubfolders_triggered(bool enable);

    // SlideShow
    void on_slideShowChanging_triggered();

    // Volume
    void on_nextVolume_triggered();
    void on_prevVolume_triggered();

    // View
    void on_fitting_triggered(bool maximized);
    void on_dualView_triggered(bool viewdual);
    void on_rightSideBook_triggered(bool rightSideBook);
    void on_wideImageAsOneView_triggered(bool wideImage);
    void on_firstImageAsOneView_triggered(bool firstImage);
    void on_dontEnlargeSmallImagesOnFitting(bool enable);
    void onActionSeparatePagesWhenWideImage_triggered(bool enable);
    void onActionLoupe_triggered(bool enable);
    void onActionScrollWithCursorWhenZooming_triggered(bool enable);
    void onActionShowFullscreenSignage_triggered(bool enable);
    void onActionHideMouseCursorInFullscreen_triggered(bool enable);

    void on_scaleUp_triggered() { changeZoom(true); }
    void on_scaleDown_triggered() { changeZoom(false); }
    void on_openFiler_triggered();
    void on_copyPage_triggered();
    void on_copyFile_triggered();
    void on_copyAsPath_triggered();

    // Retouch
    void onBrightness_valueChanged(ImageRetouch params);

private:
    PageLayout pageLayout() const;
    void observeScreen(QScreen *display);
    bool updatePixelRatio();
    void setSceneRectMode(const PageLayout &layout, const QRect &sceneRect, bool printSizeUnavailable);
    bool hideScrollBars() const;
    void changeZoom(bool increase);
    void turnPage(PageManager::Direction direction, bool crossVolumes);

    void updateFilename(int index, PageLayout::Alignment side);
    QLabel *m_filenames[2]{};
    DisplayPages m_pages;

    SavedPoint m_ptLeftTop;
    ViewerProfile &m_profile;
    Qt::AnchorPoint m_hoverState;
    qreal m_zoom = 1.0;
    QHash<QString, int> m_pageRotations;
    QCursor m_loupeCursor;

    PageManager* m_pageManager;
    ShaderManager m_effectManager;
    QTimer* m_slideshowTimer;

    qreal m_loupeFactor;

    int m_readyStack;
    bool m_lastLoupeMode = false;
    qreal m_beforeScale;
    qreal m_lastScreenPixelRatio;
    QMetaObject::Connection m_resolutionChanged;
    bool m_printSizeUnavailable = false;
    bool m_centerHeightFit = false;

    bool m_isMouseDown;
    bool m_skipResizeEvent;
    bool m_resizing = false;
    bool m_isFullScreen;
    bool m_scrollMode;
    bool m_pageBacking;
    bool m_loupeEnable;

    // Loupe
    QPoint m_loupeBasePos;
    QRect m_sceneRect;
    QPoint m_scrollBaseValues;

    // Brightness
    ImageRetouch m_retouchParams;
};



#endif // IMAGEVIEW_H
