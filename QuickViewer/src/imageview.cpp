#include <QtWidgets>
#ifndef QV_WITHOUT_OPENGL
#  include <QtOpenGL>
#endif

#include "imageview.h"
#include "viewertrace.h"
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

void ImageView::paintEvent(QPaintEvent *event)
{
    QGraphicsView::paintEvent(event);
    if (m_pageManager)
        m_pageManager->pagePainted();
}

void ImageView::setPageManager(PageManager *manager)
{
    m_pageManager = manager;
    manager->setViewportSize(viewport()->size());
    connect(manager, &PageManager::pagesCleared, this, &ImageView::clearImages);
    connect(manager, &PageManager::comparisonRefined, this, [this, manager] {
        const auto &panels = manager->currentPageContent();
        // A newly decoded or replaced image can change whether a difference
        // is possible. Only add or remove the third slot.
        while (m_pages.size() > size_t(panels.size())) {
            m_pages.pop_back();
            if (auto *label = m_filenames[m_pages.size()])
                label->hide();
        }
        for (int i = 0; i < panels.size(); ++i) {
            if (i == int(m_pages.size()))
                addImage(panels.at(i));
            else
                m_pages[i].updateComparisonPanel(panels.at(i), manager->comparisonPending());
        }
    });
    connect(manager, &PageManager::readyForPaint, this, &ImageView::readyForPaint);
    connect(manager, &PageManager::firstImageReady, this, [this] {
        m_pageRotations.clear();
        readyForPaint();
        // Direct opens are rare. Present this frame before starting the
        // folder work, without pumping unrelated events or forcing turns.
        viewport()->repaint();
    });
    connect(manager, &PageManager::volumeChanged, this, [this] { m_pageRotations.clear(); });
    connect(manager, &PageManager::pageAdded, this, [this](const ImageContent &image, qvEnums::ZoomOnChange zoom) {
        if (zoom != qvEnums::KeepZoom) {
            const bool fit = zoom == qvEnums::RestoreFit;
            m_zoom = 1.0;
            if (std::exchange(m_profile.view.fitting, fit) != fit)
                emit fittingChanged(fit);
        }
        addImage(image);
    });
    connect(this, &ImageView::slideShowStarted, manager, &PageManager::onSlideShowStarted);
    connect(this, &ImageView::slideShowStopped, manager, &PageManager::onSlideShowStopped);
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


void ImageView::addImage(ImageContent image, bool append)
{
    if (!m_pageManager)
        return;
    if (!m_pageManager->comparing() || m_pages.empty()) {
        m_ptLeftTop.reset();
        m_centerHeightFit = true;
    }
    const auto part = !m_profile.view.splitWide || m_pageManager->comparing() || !image.wideImage() ? PageLayout::Whole
                    : m_pageBacking ? PageLayout::SecondHalf : PageLayout::FirstHalf;
    const auto empty = !m_pageManager->comparing() ? PageContent::Empty::Error
                     : m_pageManager->comparisonPending() ? PageContent::Empty::Pending : PageContent::Empty::Missing;
    auto &page = append ? m_pages.emplace_back(*scene(), std::move(image), part, empty)
                        : m_pages.emplace_front(*scene(), std::move(image), part, empty);
    connect(&page, &PageContent::resizeFinished, this, &ImageView::readyForPaint);
    m_effectManager.prepareInitialize();
}

void ImageView::clearImages()
{
    m_pages.clear();
    for (auto *label : m_filenames)
        if (label)
            label->hide();
}

void ImageView::updateFilename(int index, PageLayout::Alignment side)
{
    // A sibling of the scrolling viewport stays in logical screen coordinates
    // even when QGraphicsView scrolls its backing store or swaps viewports.
    auto *&label = m_filenames[index];
    if (!m_isFullScreen || !m_profile.window.fullscreenSignage || !m_pageManager->size()
        || index >= m_pageManager->currentPageCount()) {
        if (label)
            label->hide();
        return;
    }
    if (!label) {
        label = new QLabel(this);
        label->setObjectName(QStringLiteral("fullscreenFilename%1").arg(index));
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        label->setTextFormat(Qt::PlainText);
        label->setMargin(4);
        label->setAutoFillBackground(true);
        auto colors = label->palette();
        colors.setColor(QPalette::Window, QColor(0, 0, 0, 128));
        colors.setColor(QPalette::WindowText, Qt::green);
        label->setPalette(colors);
    }
    const bool comparing = m_pageManager->comparing();
    auto text = m_pageManager->currentPagePath(index);
    if (comparing && text.isEmpty())
        text = index == 2 ? tr("Difference") : tr("No image");
    text += QStringLiteral(" (%1/%2)").arg(m_pageManager->currentPage() + 1 + (comparing ? 0 : index))
                                     .arg(m_pageManager->size());
    const auto area = viewport()->geometry();
    const int width = comparing ? area.width() / m_pageManager->currentPageCount()
                                : side == PageLayout::Center ? area.width() : area.width() / 2;
    label->setText(label->fontMetrics().elidedText(text, Qt::ElideLeft, qMax(0, width - 2 * label->margin())));
    const auto size = label->sizeHint().boundedTo({width, area.height()});
    const int x = side == PageLayout::Right ? area.right() + 1 - size.width()
        : comparing && side == PageLayout::Center ? area.left() + (area.width() - size.width()) / 2 : area.left();
    label->setGeometry(QRect(QPoint(x, area.top()), size));
    label->show();
}

static QPointF scrollFraction(QPointF position, QSize viewport)
{
    const auto fraction = [](qreal cursor, int span) {
        return qBound(0.0, 2.0 * (cursor - span / 4.0) / qMax(1, span), 1.0);
    };
    return {fraction(position.x(), viewport.width()), fraction(position.y(), viewport.height())};
}

const QString &ImageView::rotationKey(const PageContent &page) const
{
    if (m_pageManager->comparing() && m_pages.size() >= 2)
        return m_pages.front().image().path.isEmpty() ? m_pages[1].image().path : m_pages.front().image().path;
    return page.image().path;
}

PageLayout ImageView::pageLayout() const
{
    const auto &view = m_profile.view;
    PageLayout layout{
        viewport()->size() * m_lastScreenPixelRatio,
        view.fitting ? view.fitMode : qvEnums::NoFitting,
        m_zoom, m_loupeEnable ? m_loupeFactor : 1.0, m_pages.size() == 2,
        view.rightToLeft, view.splitWide, view.dontEnlargeSmall
    };
    if (m_pageManager->comparing() && m_pages.size() >= 2) {
        layout.dual = layout.splitWide = false;
        const auto &left = m_pages.front().image();
        const auto &right = m_pages[1].image();
        layout.comparison = PageLayout::Comparison{left.originalSize, right.originalSize,
            left.pixels.isNull() ? right.printDpi : left.printDpi, qRound(12 * m_lastScreenPixelRatio),
            m_pages.size() == 3};
    }
    if (!view.fitting && !layout.dual && m_zoom > 1 && m_profile.shader.effect < qvEnums::UsingFixedShader) {
        if (view.scrollWithCursor) {
            layout.focus = scrollFraction(viewport()->mapFromGlobal(QCursor::pos()), viewport()->size());
            layout.cursorFocus = true;
        } else if (!m_sceneRect.isEmpty()) {
            const auto offset = mapToScene(viewport()->rect().center()) - m_sceneRect.topLeft();
            layout.focus = {offset.x() / m_sceneRect.width(), offset.y() / m_sceneRect.height()};
        }
    }
    if (layout.fit == qvEnums::FitToRealSize) {
        // QScreen reports physical DPI in device-independent units. The scene
        // uses device pixels, and the view applies the inverse ratio once.
        if (const auto *display = screen())
            layout.screenPpi = QSizeF(display->physicalDotsPerInchX(), display->physicalDotsPerInchY())
                    * display->devicePixelRatio();
    }
    if (layout.fit != qvEnums::FitToHeight || m_loupeEnable)
        return layout;

    // Reserve a horizontal bar only if the page still overflows with it.
    // Otherwise a near-fit would repeatedly toggle the bar on and off.
    const auto full = maximumViewportSize();
    layout.viewport = full * m_lastScreenPixelRatio;
    if (view.scrollWithCursor || hideScrollBars())
        return layout;
    auto reduced = layout;
    const auto height = qMax(1, full.height() - horizontalScrollBar()->sizeHint().height());
    reduced.viewport = QSize(full.width(), height) * m_lastScreenPixelRatio;
    QRect bounds;
    int index = 0;
    for (const auto &page : m_pages) {
        const auto rotation = m_pageRotations.value(rotationKey(page));
        bounds |= page.placement(reduced, index++, rotation).visible;
    }
    return bounds.width() > layout.viewport.width() ? reduced : layout;
}

void ImageView::readyForPaint()
{
    QV_TRACE(Layout);
#ifndef QV_WITHOUT_OPENGL
    if (m_profile.shader.effect > qvEnums::UsingFixedShader && !qobject_cast<QGLWidget *>(viewport()))
        setViewport(new QGLWidget(QGLFormat(QGL::SampleBuffers)));
#endif
    if (!m_pages.empty()) {
        const auto layout = pageLayout();
        const auto adjustments = layout.comparison ? ImageRetouch{} : m_retouchParams;
        if (!m_profile.shader.backgroundScaling && layout.fit == qvEnums::NoFitting && layout.loupe == 1) {
            // Queue both sides before changing either page or the scroll bars.
            // resizeFinished retries the latest zoom without blocking input.
            bool ready = true;
            int index = 0;
            for (auto &page : m_pages) {
                if (!page.prepareZoom(layout, index++, m_pageRotations.value(rotationKey(page)),
                                      m_profile.shader, adjustments))
                    ready = false;
            }
            if (!ready)
                return;
        }
        bool printSizeUnavailable = false;
        QRect sceneRect;
        int index = 0;
        for (auto &page : m_pages) {
            const auto position = page.setPageLayout(layout, index, m_pageRotations.value(rotationKey(page)),
                                                     m_profile.shader, adjustments);
            if (m_isFullScreen || m_filenames[index])
                updateFilename(index, position.align);
            m_effectManager.prepare(page.pixmapItem(), page.image(), position.visible.size());
            printSizeUnavailable |= position.printSizeUnavailable;
            sceneRect = sceneRect.united(position.visible);
            ++index;
        }
        setSceneRectMode(layout, sceneRect, printSizeUnavailable);
    }
    // QGraphicsView updates the cursor internally,
    // but QV cannot trap this event, so it forcibly clears the cursor.
    if(m_isFullScreen && m_profile.window.hideMouseCursorInFullscreen)
        setCursor(Qt::BlankCursor);
    m_effectManager.prepareFinished();
}

bool ImageView::hideScrollBars() const
{
    return m_isFullScreen ? m_profile.window.hideScrollBarInFullscreen : m_profile.window.hideWindowScrollBars;
}

void ImageView::setSceneRectMode(const PageLayout &layout, const QRect &sceneRect, bool printSizeUnavailable)
{
    const bool statusChanged = m_printSizeUnavailable != printSizeUnavailable;
    m_printSizeUnavailable = printSizeUnavailable;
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
    const bool scrolled = layout.fit != qvEnums::FitToRect || m_loupeEnable || m_lastScreenPixelRatio > 1.0;
    const bool newMode = scrolled && (available.width() < sceneRect.width() || available.height() < sceneRect.height());
    const auto oldrect = scene()->sceneRect();
    const auto newrect = newMode ? QRectF(QPoint(qMin(0, sceneRect.left()), 0),
                                         sceneRect.size().expandedTo(layout.viewport))
                                 : QRectF(QPoint(), available);
#ifdef QV_WITHOUT_OPENGL
    // Fitted photos often occupy just a fraction of the window. Let
    // Qt invalidate the item instead of the full viewport on each turn.
    // Repaint all margins whenever the visible geometry changes.
    const bool fitted = layout.fit == qvEnums::FitToRect && !newMode && !m_loupeEnable
        && !layout.dual && !layout.splitWide && m_pages.size() == 1
        && !m_pageRotations.value(m_pages.front().image().path);
    const auto mode = fitted ? BoundingRectViewportUpdate : FullViewportUpdate;
    if (mode != viewportUpdateMode()) {
        setViewportUpdateMode(mode);
        viewport()->update();
    } else if (fitted && (oldPage != sceneRect || oldrect != newrect)) {
        viewport()->update();
    }
#endif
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
            if (layout.fit != qvEnums::FitToHeight)
                scrollOnZoomMode(viewport()->mapFromGlobal(QCursor::pos()));
        } else {
            const bool heightFit = layout.fit == qvEnums::FitToHeight;
            const bool horizontal = !heightFit || layout.viewport.height() < available.height();
            setHorizontalScrollBarPolicy(!hideScrollBars() && horizontal ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
            setVerticalScrollBarPolicy(!hideScrollBars() && !heightFit ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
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
        const qreal scale = m_pages.front().scale();
        zoomChanged = !qFuzzyCompare(scale, m_beforeScale);
        // Center a new height fit. Adding or removing the difference panel
        // changes the row width but keeps the originals at the same scale.
        if (layout.fit == qvEnums::FitToHeight && !m_loupeEnable && !afterLoupe
                && (m_centerHeightFit || (layout.comparison ? zoomChanged : oldPage != m_sceneRect))) {
            centerOn(QRectF(m_sceneRect).center());
            m_centerHeightFit = false;
        }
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
    if (zoomChanged || statusChanged || oldrect != newrect)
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

void ImageView::scrollOnZoomMode(QPointF position)
{
    const auto fraction = scrollFraction(position, viewport()->size());
    const auto scroll = [](QScrollBar *bar, qreal fraction) {
        bar->setValue(bar->minimum() + qRound(fraction * (bar->maximum() - bar->minimum())));
    };
    scroll(horizontalScrollBar(), fraction.x());
    scroll(verticalScrollBar(), fraction.y());
}

void ImageView::showEvent(QShowEvent *event)
{
    QGraphicsView::showEvent(event);
    if (auto *handle = window()->windowHandle()) {
        connect(handle, &QWindow::screenChanged, this, &ImageView::observeScreen, Qt::UniqueConnection);
        observeScreen(handle->screen());
    }
}

void ImageView::observeScreen(QScreen *display)
{
    disconnect(m_resolutionChanged);
    if (!display)
        return;
    // Moving to a different display can change print size without resizing the window.
    const auto refresh = [this] {
        if (updatePixelRatio() || (m_profile.view.fitting && m_profile.view.fitMode == qvEnums::FitToRealSize))
            readyForPaint();
    };
    m_resolutionChanged = connect(display, &QScreen::physicalDotsPerInchChanged, this, refresh);
    refresh();
}

bool ImageView::updatePixelRatio()
{
    const auto ratio = devicePixelRatioF();
    if (m_lastScreenPixelRatio == ratio)
        return false;
    m_lastScreenPixelRatio = ratio;
    resetViewportFactors();
    return true;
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
        for (auto &page : m_pages)
            page.setCursor(cursor);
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
    updatePixelRatio();
    if (!m_skipResizeEvent) {
        readyForPaint();
        m_pageManager->pageChanged();
    }
}

void ImageView::turnPage(PageManager::Direction direction, bool crossVolumes)
{
    const bool back = direction == PageManager::Backward;
    if (!m_pages.empty() && m_profile.view.splitWide && m_pages.front().turnHalf(back)) {
        readyForPaint();
        return;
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
    m_pageRotations[rotationKey(m_pages.front())] += 90;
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
    // A comparison can still be decoding after the turn was accepted.
    if (!m_pageManager->nextPage())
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
    // The side navigation zones still need the last pan step at either edge.
    if (m_scrollMode && m_profile.view.scrollWithCursor && !m_loupeEnable)
        scrollOnZoomMode(e->position());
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
    if(m_loupeEnable)
        scrollOnLoupeMode();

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

void ImageView::setupViewport(QWidget *widget)
{
    QGraphicsView::setupViewport(widget);
    widget->setMouseTracking(true);
    emit viewportChanged(widget);
}

bool ImageView::viewportEvent(QEvent *event)
{
    // Returning to a window may deliver Enter or WindowActivate without a
    // subsequent move. Never require a button press to resume following.
    if (event->type() == QEvent::Enter || event->type() == QEvent::WindowActivate) {
        if (!viewport()->hasMouseTracking())
            viewport()->setMouseTracking(true);
        if (m_scrollMode && m_profile.view.scrollWithCursor && !m_loupeEnable) {
            const auto point = event->type() == QEvent::Enter
                ? static_cast<QEnterEvent *>(event)->position()
                : QPointF(viewport()->mapFromGlobal(QCursor::pos()));
            if (viewport()->rect().contains(point.toPoint()))
                scrollOnZoomMode(point);
        }
    } else if (event->type() == QEvent::Leave) {
        m_hoverState = Qt::AnchorHorizontalCenter;
    }
    return QGraphicsView::viewportEvent(event);
}

bool ImageView::scrollsManually() const
{
    return m_scrollMode && !m_profile.view.scrollWithCursor;
}

void ImageView::wheelEvent(QWheelEvent *event)
{
    if (!m_loupeEnable) {
        QGraphicsView::wheelEvent(event);
        return;
    }
    const int y = event->angleDelta().y();
    if (y < 0)
        m_loupeFactor = qMax(1.5, m_loupeFactor - 0.5);
    else if (y > 0)
        m_loupeFactor += 0.5;
    readyForPaint();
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
        m_centerHeightFit = true;
        resetViewportFactors();
        emit fittingChanged(m_profile.view.fitting);
        readyForPaint();
    } else {
        // When turning off fitting mode, use the scale up event handler instead.
        on_scaleUp_triggered();
    }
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
    const auto current = m_profile.view.fitting ? m_pages.front().scale() : m_zoom;
    setManualZoom(PageLayout::zoomStep(current, increase));
}

void ImageView::setManualZoom(qreal factor)
{
    if (m_pages.empty() || (!m_profile.view.fitting && factor == m_zoom))
        return;
    m_zoom = factor;
    if (std::exchange(m_profile.view.fitting, false))
        emit fittingChanged(false);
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
    QString path = m_pageManager->isArchive() ? m_pageManager->volumePath() : m_pageManager->currentPagePath();
    if (path.isEmpty())
        return;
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
    clipboard->setImage(m_pages[0].image().pixels);
}

void ImageView::on_copyAsPath_triggered()
{
    const auto path = m_pageManager->currentPagePath();
    if (!path.isEmpty())
        qApp->clipboard()->setText('"' + path + '"');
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
