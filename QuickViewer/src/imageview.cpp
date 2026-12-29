#include <QtWidgets>
#ifndef QV_WITHOUT_OPENGL
#  include <QtOpenGL>
#endif

#include "imageview.h"
#include "viewershortcuts.h"
#include "qvapplication.h"

ImageView::ImageView(QWidget *parent)
    : QGraphicsView(parent)
    , m_profile(qApp->profile())
    , m_hoverState(Qt::AnchorHorizontalCenter)
    , m_loupeCursor(QCursor(QPixmap(":/icons/loupe_cursor"), 20, 23))
    , m_pageManager(nullptr)
    , m_effectManager(this, m_profile.shader)
    , m_slideshowTimer(nullptr)
    , m_loupeFactor(3.0)
    , m_isMouseDown(false)
    , m_skipResizeEvent(false)
    , m_isFullScreen(false)
    , m_scrollMode(false)
    , m_pageBacking(false)
    , m_loupeEnable(false)
    , m_beforeScale(0)
    , m_readyStack(0)
    , m_lastScreenPixelRatio(1.0)
{
    setScene(new QGraphicsScene(this));
    setResizeAnchor(QGraphicsView::AnchorViewCenter);
    setAcceptDrops(false);
#ifdef QV_WITHOUT_OPENGL
    setViewport(new QWidget);
#else
    if (m_profile.shader.effect > qvEnums::UsingFixedShader)
        setViewport(new QGLWidget(QGLFormat(QGL::SampleBuffers)));
#endif

    setMouseTracking(true);
    resetBackgroundColor();
    setAttribute(Qt::WA_AcceptTouchEvents);

}

void ImageView::setPageManager(PageManager *manager)
{
    m_pageManager = manager;
    manager->setViewportSize(viewport()->size());
    connect(manager, SIGNAL(pagesNolongerNeeded()), this, SLOT(on_clearImages_triggered()));
    connect(manager, SIGNAL(readyForPaint()), this, SLOT(readyForPaint()));
    connect(manager, SIGNAL(volumeChanged(QString)), this, SLOT(on_volumeChanged_triggered(QString)));
    connect(manager, SIGNAL(pageAdded(ImageContent, bool)), this, SLOT(on_addImage_triggered(ImageContent, bool)));
    connect(this, SIGNAL(slideShowStarted()), manager, SLOT(onSlideShowStarted()));
    connect(this, SIGNAL(slideShowStopped()), manager, SLOT(onSlideShowStopped()));
}

void ImageView::toggleSlideShow()
{
    if(!m_pageManager)
        return;
    if(m_slideshowTimer) {
        delete m_slideshowTimer;
        m_slideshowTimer = nullptr;
        emit slideShowStopped();
        return;
    }
    m_slideshowTimer = new QTimer(this);
    connect(m_slideshowTimer, SIGNAL(timeout()), this, SLOT(on_slideShowChanging_triggered()));
    m_slideshowTimer->start(m_profile.slideshow.intervalMs);
    emit slideShowStarted();
}

void ImageView::resetBackgroundColor()
{
//    QColor bg = m_profile.view.background;
//    setStyleSheet(QString("background-color:") + bg.name(QColor::HexArgb));
    if(!m_profile.view.checkered) {
        setBackgroundBrush(QBrush(m_profile.view.background, Qt::SolidPattern));
        return;
    }
    QPixmap pix(16, 16);
    pix.fill(m_profile.view.background);
    QPainter paint(&pix);
    QBrush brush2(m_profile.view.alternateBackground, Qt::SolidPattern);
    paint.fillRect(QRect(0, 0, 8, 8), brush2);
    paint.fillRect(QRect(8, 8, 8, 8), brush2);
    QBrush brush(pix);
    setBackgroundBrush(brush);
}


void ImageView::on_volumeChanged_triggered(QString )
{
    m_pageRotations.clear();
}

bool ImageView::on_addImage_triggered(ImageContent ic, bool pageNext)
{
    if(m_pageManager == nullptr) return false;
    m_ptLeftTop.reset();
    QGraphicsScene *s = scene();
    auto &page = pageNext ? m_pages.emplace_back(s, std::move(ic), m_profile.view.splitWide)
                          : m_pages.emplace_front(s, std::move(ic), m_profile.view.splitWide);
    if (m_pageBacking && page.part == PageLayout::FirstHalf)
        page.part = PageLayout::SecondHalf;
    connect(&page, &PageContent::resizeFinished, this, &ImageView::readyForPaint);
    m_effectManager.prepareInitialize();
    return page.Ic.Image.width() > page.Ic.Image.height();
}

void ImageView::on_clearImages_triggered()
{
    m_pages.clear();
}

void ImageView::readyForPaint()
{
#ifndef QV_WITHOUT_OPENGL
    if (m_profile.shader.effect > qvEnums::UsingFixedShader && !qobject_cast<QGLWidget *>(viewport()))
        setViewport(new QGLWidget(QGLFormat(QGL::SampleBuffers)));
#endif
    if (!m_pages.empty()) {
        const PageLayout layout{
            viewport()->size() * m_lastScreenPixelRatio,
            m_profile.view.fitting ? m_profile.view.fitMode : qvEnums::NoFitting,
            m_zoom, m_loupeEnable ? m_loupeFactor : 1.0, m_pages.size() == 2,
            m_profile.view.rightToLeft, m_profile.view.splitWide, m_profile.view.dontEnlargeSmall
        };
        QRect sceneRect;
        int index = 0;
        for (auto &page : m_pages) {
            const auto position = page.setPageLayout(layout, index, m_pageRotations.value(page.Ic.Path),
                                                     m_profile.shader.effect, m_retouchParams);
            page.Text = m_profile.window.fullscreenSignage && m_isFullScreen ? m_pageManager->pageSignage(index) : "";
            page.resetSignage(viewport()->rect(), position.align);
            m_effectManager.prepare(dynamic_cast<QGraphicsPixmapItem *>(page.GrItem), page.Ic, position.visible.size());
            sceneRect = sceneRect.united(position.visible);
            ++index;
        }
        setSceneRectMode(layout.fit != qvEnums::FitToRect || m_loupeEnable
                         || m_lastScreenPixelRatio > 1.0, sceneRect);
    }
    // QGraphicsView updates the cursor internally,
    // but QV cannot trap this event, so it forcibly clears the cursor.
    if(m_isFullScreen && m_profile.window.hideMouseCursorInFullscreen)
        setCursor(Qt::BlankCursor);
    m_effectManager.prepareFinished();
}

void ImageView::setSceneRectMode(bool scrolled, const QRect &sceneRect)
{
    // Remember the point inside the previous page, including any margins.
    const auto oldPage = m_sceneRect;
    const auto center = mapToScene(viewport()->rect().center());
    ++m_readyStack;
    const bool outer = m_readyStack == 1;
    const bool afterLoupe = !m_loupeEnable && m_lastLoupeMode;
    if (m_loupeEnable && !m_lastLoupeMode)
        m_scrollBaseValues = QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
    m_lastLoupeMode = m_loupeEnable;
    if (!m_loupeEnable)
        m_sceneRect = sceneRect;

    const auto available = maximumViewportSize() * m_lastScreenPixelRatio;
    const bool newMode = scrolled && (available.width() < sceneRect.width() || available.height() < sceneRect.height());
    const auto oldrect = scene()->sceneRect();
    const auto newrect = newMode ? QRectF(QPoint(qMin(0, sceneRect.left()), 0),
                                         sceneRect.size().expandedTo(viewport()->size() * m_lastScreenPixelRatio))
                                 : QRectF(QPoint(), available);
    scene()->setSceneRect(newrect);
    if(newMode) {
        if(m_loupeEnable) {
            m_loupeBasePos = mapFromGlobal(QCursor::pos());
            setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            setDragMode(QGraphicsView::NoDrag);
            scrollOnLoupeMode();
        } else if(m_profile.view.scrollWithCursor) {
            setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            setDragMode(QGraphicsView::NoDrag);
            scrollOnZoomMode();
        } else {
            // Since Qt :: ScrollBarAsNeeded does not work correctly, judge the display state on its own and switch.
            bool willBeHide = m_isFullScreen && m_profile.window.hideScrollBarInFullscreen;
            setHorizontalScrollBarPolicy(!willBeHide && size().width() < sceneRect.width()+verticalScrollBar()->width() ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff );
            setVerticalScrollBarPolicy(!willBeHide && size().height() < sceneRect.height()+horizontalScrollBar()->height() ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff );
            setDragMode(QGraphicsView::ScrollHandDrag);
            if(afterLoupe) {
                horizontalScrollBar()->setValue(m_scrollBaseValues.x());
                verticalScrollBar()->setValue(m_scrollBaseValues.y());
            }
        }
    } else {
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setDragMode(QGraphicsView::NoDrag);
    }

    bool zoomChanged = false;
    if (outer && !m_pages.empty()) {
        const qreal scale = m_pages.front().DrawScale;
        zoomChanged = !qFuzzyCompare(scale, m_beforeScale);
        if (zoomChanged && !m_profile.view.fitting && !m_profile.view.scrollWithCursor
                && !m_loupeEnable && !afterLoupe && !oldPage.isEmpty()) {
            const QPointF offset = center - oldPage.topLeft();
            centerOn(m_sceneRect.left() + offset.x() * m_sceneRect.width() / oldPage.width(),
                     m_sceneRect.top() + offset.y() * m_sceneRect.height() / oldPage.height());
        }
        m_beforeScale = scale;
    }

    if(m_scrollMode != newMode)
        emit scrollModeChanged(m_scrollMode = newMode);
    if (zoomChanged || oldrect != newrect)
        emit zoomingChanged();

    m_readyStack--;
}

void ImageView::scrollOnLoupeMode()
{
    QPoint cursorPos = QCursor::pos();
//    QPoint cursorPos0 = QCursor::pos();
    cursorPos = mapFromGlobal(cursorPos);
    const QRectF sceneRect = scene()->sceneRect();

    // The scrolling of the enlarged image is completed by moving the cursor
    // at a distance of half the distance from the first clicked coordinate to the edge of the window
    QRectF L = sceneRect;
    QRect  K = m_sceneRect;
    QPoint V = m_scrollBaseValues;
    K.moveTo(K.left()-V.x(), K.top()-V.y());
    QPoint S = m_loupeBasePos;
    QPoint R((S.x()-K.left())*L.width()/K.width()+L.left(),
             (S.y()-K.top())*L.height()/K.height()+L.top());
    QPoint Q = R-S;

    horizontalScrollBar()->setValue(cursorPos.x() < S.x()
        ? L.left() + (Q.x() - L.left()) * (2*cursorPos.x() - S.x()) / S.x()
        : L.right() - (L.right() - Q.x()) * (S.x() + width() - 2*cursorPos.x()) / (width() - S.x())
    );
    verticalScrollBar()->setValue(cursorPos.y() < S.y()
        ? L.top() + (Q.y() - L.top()) * (2*cursorPos.y() - S.y()) / S.y()
        : L.bottom() - (L.bottom() - Q.y()) * (S.y() + height() - 2*cursorPos.y()) / (height() - S.y())
    );
//    qDebug() << "S" << S << "K" << K << "L" << L << "R" << R << "scroolBase" << m_scrollBaseValues;
}

void ImageView::scrollOnZoomMode()
{
    QPoint cursorPos = QCursor::pos();
    cursorPos = mapFromGlobal(cursorPos);
    cursorPos = QPoint(cursorPos.x() < width()/4 ? 0 : (cursorPos.x()- width()/4)*4/2,
                       cursorPos.y() < height()/4 ? 0 : (cursorPos.y()- height()/4)*4/2);
    const QRectF sceneRect = scene()->sceneRect();
    horizontalScrollBar()->setValue(horizontalScrollBar()->minimum()+cursorPos.x()*(horizontalScrollBar()->maximum()-horizontalScrollBar()->minimum())/width());
    verticalScrollBar()->setValue(horizontalScrollBar()->minimum()+cursorPos.y()*(verticalScrollBar()->maximum()-horizontalScrollBar()->minimum())/height());
}

void ImageView::resetViewportFactors()
{
    const qreal scale = 1.0 / m_lastScreenPixelRatio;
    setTransform(QTransform::fromScale(scale, scale));
}

void ImageView::setCursor(const QCursor &cursor)
{
    // QGraphicsView is made up of layers of widgets, views, and items, all of which have setCursor()
    QGraphicsView::setCursor(cursor);
    if (m_isFullScreen && m_profile.window.hideMouseCursorInFullscreen){
        viewport()->setCursor(cursor);
        for (auto& page : m_pages) {
            if(page.GrItem != nullptr){
                page.GrItem->setCursor(cursor);
            }
        }
    }
}

//void ImageView::paintEvent(QPaintEvent *event)
//{
////    readyForPaint();
//    QGraphicsView::paintEvent(event);
//}

void ImageView::resizeEvent(QResizeEvent *event)
{
    // A scrollbar can resize the viewport while zooming. Keep the current
    // scene bounds until the next layout so the scroll position survives.
    if (scene() && m_pages.empty() && !m_isFullScreen) {
        scene()->setSceneRect(QRect(QPoint(), event->size()));
    }
    QGraphicsView::resizeEvent(event);
    if (!m_pageManager)
        return;
    m_pageManager->setViewportSize(viewport()->size());
    if (m_resizing)
        return;
    const QScopedValueRollback guard(m_resizing, true);
    const auto ratio = screen()->devicePixelRatio();
    if (m_lastScreenPixelRatio != ratio) {
        m_lastScreenPixelRatio = ratio;
        resetViewportFactors();
    }
    if (!m_skipResizeEvent) {
        readyForPaint();
        m_pageManager->pageChanged();
    }
}

void ImageView::turnPage(PageManager::Direction direction, bool crossVolumes)
{
    const bool back = direction == PageManager::Backward;
    if (!m_pages.empty() && m_profile.view.splitWide) {
        auto &half = m_pages.front().part;
        if (half == (back ? PageLayout::SecondHalf : PageLayout::FirstHalf)) {
            half = back ? PageLayout::FirstHalf : PageLayout::SecondHalf;
            readyForPaint();
            return;
        }
    }
    const QScopedValueRollback backing(m_pageBacking, back && !crossVolumes);
    if (m_pageManager)
        m_pageManager->turnPage(direction, crossVolumes);
    if (isSlideShow())
        toggleSlideShow();
}

void ImageView::on_fastForwardPage_triggered()
{
    if(m_pageManager)
        m_pageManager->fastForwardPage();
    if(isSlideShow())
        toggleSlideShow();
}

void ImageView::on_fastBackwardPage_triggered()
{
    if(m_pageManager)
        m_pageManager->fastBackwardPage();
    if(isSlideShow())
        toggleSlideShow();
}

void ImageView::on_firstPage_triggered()
{
    if(m_pageManager)
        m_pageManager->firstPage();
    if(isSlideShow())
        toggleSlideShow();
}

void ImageView::on_lastPage_triggered()
{
    if(m_pageManager)
        m_pageManager->lastPage();
    if(isSlideShow())
        toggleSlideShow();
}

void ImageView::on_nextOnlyOnePage_triggered()
{
    if(m_pageManager)
        m_pageManager->nextOnlyOnePage();
}

void ImageView::on_prevOnlyOnePage_triggered()
{
    if(m_pageManager)
        m_pageManager->prevOnlyOnePage();
}

void ImageView::on_rotatePage_triggered()
{
    if (m_pages.empty())
        return;
    m_pageRotations[m_pages.front().Ic.Path] += 90;
    readyForPaint();
}

void ImageView::on_showSubfolders_triggered(bool enable)
{
    m_profile.files.recursive = enable;
    if(m_pageManager->isFolder()) {
        m_pageManager->reloadVolumeAfterRemoveImage();
    }
}

void ImageView::on_slideShowChanging_triggered()
{
    int page = m_pageManager->currentPage();
    m_pageManager->nextPage();
    if(page == m_pageManager->currentPage())
        m_pageManager->firstPage();
}


void ImageView::on_nextVolume_triggered()
{
    if(m_pageManager)
        m_pageManager->nextVolume();
}

void ImageView::on_prevVolume_triggered()
{
    if(m_pageManager)
        m_pageManager->prevVolume();
}

void ImageView::onActionShowFullscreenSignage_triggered(bool enable)
{
    m_profile.window.fullscreenSignage = enable;
    readyForPaint();
}

void ImageView::onActionHideMouseCursorInFullscreen_triggered(bool enable)
{
    m_profile.window.hideMouseCursorInFullscreen = enable;
}

#define HOVER_BORDER 20
//#define NOT_HOVER_AREA 100

void ImageView::mouseMoveEvent(QMouseEvent *e)
{
    QGraphicsView::mouseMoveEvent(e);
//    qDebug() << "m_profile.window.hideMouseCursorInFullscreen" << m_profile.window.hideMouseCursorInFullscreen;
    int NOT_HOVER_AREA = width() / 3;
    int hover_border = m_profile.window.largeToolbarIcons ? 3 * HOVER_BORDER : HOVER_BORDER;
    if(e->pos().x() < hover_border && e->pos().y() < height()- hover_border) {
        if(m_hoverState != Qt::AnchorLeft)
            emit anchorHovered(Qt::AnchorLeft);
        m_hoverState = Qt::AnchorLeft;
        if(m_isFullScreen && m_profile.window.hideMouseCursorInFullscreen)
            setCursor(Qt::BlankCursor);
        else
            setCursor(Qt::PointingHandCursor);
        return;
    }
    if(e->pos().x() > width()- hover_border) {
        if(m_hoverState != Qt::AnchorRight)
            emit anchorHovered(Qt::AnchorRight);
        m_hoverState = Qt::AnchorRight;
        if(m_isFullScreen && m_profile.window.hideMouseCursorInFullscreen)
            setCursor(Qt::BlankCursor);
        else
            setCursor(Qt::PointingHandCursor);

        return;
    }
    if(m_isFullScreen && m_profile.window.hideMouseCursorInFullscreen)
        setCursor(Qt::BlankCursor);
    else if(m_profile.view.loupe) {
        setCursor(m_loupeCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }
//    qDebug() << m_profile.view.scrollWithCursor << scene()->sceneRect() << size();
    if(m_loupeEnable)
        scrollOnLoupeMode();
    else if(m_profile.view.scrollWithCursor && (scene()->sceneRect().width() > width() || scene()->sceneRect().height() > height())) {
        scrollOnZoomMode();
    }

    if(e->pos().y() < hover_border) {
        if(m_hoverState != Qt::AnchorTop)
           emit anchorHovered(Qt::AnchorTop);
        m_hoverState = Qt::AnchorTop;
        return;
    }
    if(e->pos().y() > height()- hover_border && e->pos().x() > NOT_HOVER_AREA) {
        if(m_hoverState != Qt::AnchorBottom)
           emit anchorHovered(Qt::AnchorBottom);
        m_hoverState = Qt::AnchorBottom;
        return;
    }
    if(m_hoverState != Qt::AnchorHorizontalCenter)
       emit anchorHovered(Qt::AnchorHorizontalCenter);
    m_hoverState = Qt::AnchorHorizontalCenter;
}

void ImageView::wheelEvent(QWheelEvent *event)
{
    int delta_y = event->angleDelta().y();
    int delta = delta_y < 0 ? -Q_MOUSE_DELTA : delta_y > 0 ? Q_MOUSE_DELTA : 0;
    QMouseValue mv(QKeySequence(event->modifiers()), event->buttons(), delta);
    QAction *action = m_shortcuts ? m_shortcuts->actionFor(mv) : nullptr;
    if (action && (action->objectName() == "actionZoomIn" || action->objectName() == "actionZoomOut")) {
        action->trigger();
        event->accept();
        return;
    }
    if(m_loupeEnable) {
        if(delta_y < 0)
            m_loupeFactor = qMax(1.5, m_loupeFactor-0.5);
        if(delta_y > 0)
            m_loupeFactor += 0.5;
        readyForPaint();
        return;
    }
    if (m_profile.view.scrollWithCursor && action) {
        action->trigger();
        event->accept();
        return;
    }
    QGraphicsView::wheelEvent(event);
}

void ImageView::mousePressEvent(QMouseEvent *event)
{
    if(!m_profile.view.loupe || (event->buttons() != Qt::LeftButton)) {
        QGraphicsView::mousePressEvent(event);
        return;
    }
    m_loupeEnable = true;
    readyForPaint();
}

void ImageView::mouseReleaseEvent(QMouseEvent *event)
{
    if(!m_profile.view.loupe || (event->buttons() & Qt::LeftButton)) {
        QGraphicsView::mouseReleaseEvent(event);
        return;
    }
    m_loupeEnable = false;
    readyForPaint();
}

void ImageView::on_fitting_triggered(bool enable)
{
    if (enable) {
        m_profile.view.fitting = true;
        emit fittingChanged(m_profile.view.fitMode);
        readyForPaint();
    } else {
        // When turning off fitting mode, use the scale up event handler instead.
        on_scaleUp_triggered();
    }
}

void ImageView::on_fitToWindow_triggered(bool)
{
    m_profile.view.fitMode = qvEnums::FitToRect;
    on_fitting_triggered(true);
}

void ImageView::on_fitToWidth_triggered(bool)
{
    m_profile.view.fitMode = qvEnums::FitToWidth;
    on_fitting_triggered(true);
}

void ImageView::on_dualView_triggered(bool viewdual)
{
    m_profile.view.dual = viewdual;

    m_pageManager->reloadCurrentPage();
}

void ImageView::on_rightSideBook_triggered(bool rightSideBook)
{
    m_profile.view.rightToLeft = rightSideBook;
    readyForPaint();
}

void ImageView::changeZoom(bool increase)
{
    if (m_pages.empty())
        return;
    const bool fitted = m_profile.view.fitting;
    m_zoom = PageLayout::zoomStep(fitted ? m_pages.front().DrawScale : m_zoom, increase);
    if (fitted) {
        m_profile.view.fitting = false;
        emit fittingChanged(m_profile.view.fitMode);
    }
    readyForPaint();
}

void ImageView::on_wideImageAsOneView_triggered(bool wideImage)
{
    m_profile.view.wideAlone = wideImage;
    m_pageManager->reloadCurrentPage();
}

void ImageView::on_firstImageAsOneView_triggered(bool firstImage)
{
    m_profile.view.coverAlone = firstImage;
    m_pageManager->reloadCurrentPage();
}

void ImageView::on_dontEnlargeSmallImagesOnFitting(bool enable)
{
    m_profile.view.dontEnlargeSmall = enable;
    readyForPaint();
}

void ImageView::onActionSeparatePagesWhenWideImage_triggered(bool enable)
{
    m_profile.view.splitWide = enable;
    readyForPaint();
}

void ImageView::onActionLoupe_triggered(bool enable)
{
    m_profile.view.loupe = enable;
    if(!enable) {
        m_loupeEnable = false;
        readyForPaint();
    }
}

void ImageView::onActionScrollWithCursorWhenZooming_triggered(bool enable)
{
    m_profile.view.scrollWithCursor = enable;
    readyForPaint();
}

void ImageView::on_openFiler_triggered()
{
    if(!m_pageManager)
        return;
    QString path = m_pageManager->volumePath();
    if(m_pageManager->isFolder()) {
        path = m_pageManager->currentPagePath();
    }
#if defined(Q_OS_WIN)
    const QString explorer = QLatin1String("explorer.exe ");
    QFileInfo fi(path);

    // canonicalFilePath returns empty if the file does not exist
    if( !fi.canonicalFilePath().isEmpty() ) {
        QString nativeArgs;
        if (!fi.isDir()) {
            nativeArgs += QLatin1String("/select,");
        }
        nativeArgs += QLatin1Char('"');
        nativeArgs += QDir::toNativeSeparators(fi.canonicalFilePath());
        nativeArgs += QLatin1Char('"');

        qDebug() << "OO Open explorer commandline:" << explorer << nativeArgs;
        QProcess p;
        // QProcess on Windows tries to wrap the whole argument/program string
        // with quotes if it detects a space in it, but explorer wants the quotes
        // only around the path. Use setNativeArguments to bypass this logic.
        p.setNativeArguments(nativeArgs);
        p.start(explorer);
        p.waitForFinished(5000);
    }
#else
    if(!QFileInfo(path).isDir()) {
        QDir dir(path);
        dir.cdUp();
        path = dir.path();
    }
    QUrl url = QString("file:///%1").arg(path);
    QDesktopServices::openUrl(url);
#endif
}

void ImageView::on_copyPage_triggered()
{
    if(m_pages.empty())
        return;
    QClipboard* clipboard = qApp->clipboard();
    clipboard->setImage(m_pages[0].Ic.Image);
}

void ImageView::on_copyFile_triggered()
{
    const auto path = m_pageManager->currentPagePath();
    if (path.isEmpty())
        return;

    auto *mime = new QMimeData;
    mime->setText(path);
    // An archive member has a viewer path but no file that Explorer can paste.
    if (m_pageManager->isFolder() && QFileInfo(path).isFile())
        mime->setUrls({QUrl::fromLocalFile(QDir::fromNativeSeparators(path))});
    qApp->clipboard()->setMimeData(mime);
}

void ImageView::onBrightness_valueChanged(ImageRetouch params)
{
    m_retouchParams = params;
    readyForPaint();
}
