#include "viewerinput.h"

#include "imageview.h"
#include "ui_mainwindow.h"
#include "viewershortcuts.h"

#include <QApplication>
#include <QScrollBar>
#include <utility>

ViewerInput::ViewerInput(Ui::MainWindow &ui, ViewerShortcuts &shortcuts)
    : m_ui(ui), m_shortcuts(shortcuts)
{
}

void ViewerInput::attach()
{
    auto *view = m_ui.graphicsView;
    view->installEventFilter(this);
    view->viewport()->installEventFilter(this);
    connect(view, &ImageView::viewportChanged, this, [this](QWidget *viewport) {
        viewport->installEventFilter(this);
    });
}

bool ViewerInput::wheel(QWheelEvent &event)
{
    m_pendingClick = false;
    const int y = event.angleDelta().y();
    if (!y)
        return false;

    const QMouseValue binding(QKeySequence(event.modifiers()), event.buttons(),
                              y > 0 ? Q_MOUSE_DELTA : -Q_MOUSE_DELTA);
    auto *action = m_shortcuts.actionFor(binding);
    if (!action)
        return false;
    const auto *view = m_ui.graphicsView;
    if (action != m_ui.actionZoomIn && action != m_ui.actionZoomOut
            && (view->isLoupeActive() || view->scrollsManually()))
        return false;
    event.accept();
    action->trigger();
    return true;
}

bool ViewerInput::keyPress(const QKeyEvent &event)
{
    auto *view = m_ui.graphicsView;
    const auto key = event.keyCombination();
    if (view->scrollsManually()) {
        const auto step = ViewerShortcuts::scrollDirection(key) * 300;
        if (!step.isNull()) {
            auto *bar = step.x() ? view->horizontalScrollBar() : view->verticalScrollBar();
            bar->setValue(bar->value() + (step.x() ? step.x() : step.y()));
            return true;
        }
    }
    if (auto *action = m_shortcuts.actionFor(QKeySequence(key))) {
        if (!event.isAutoRepeat() || action->autoRepeat())
            action->trigger();
        return true;
    }
    return false;
}

bool ViewerInput::mousePress(const QMouseEvent &event)
{
    auto *view = m_ui.graphicsView;
    const bool plain = event.modifiers() == Qt::NoModifier;
    m_pendingClick = plain && event.buttons() == Qt::RightButton;
    if (m_pendingClick)
        return false; // Windows delivers the context menu on release.
    if (event.button() == Qt::LeftButton) {
        if (view->hoverState() == Qt::AnchorLeft) {
            m_ui.actionTurnPageOnLeft->trigger();
            return true;
        }
        if (view->hoverState() == Qt::AnchorRight) {
            m_ui.actionTurnPageOnRight->trigger();
            return true;
        }
        if (plain && event.buttons() == Qt::LeftButton && view->isScrollMode())
            return false;
    }
    if (auto *action = m_shortcuts.actionFor(QMouseValue(QKeySequence(event.modifiers()), event.buttons(), 0))) {
        action->trigger();
        return true;
    }
    return false;
}

bool ViewerInput::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_ui.graphicsView)
        return event->type() == QEvent::Wheel && wheel(*static_cast<QWheelEvent *>(event));

    switch (event->type()) {
    case QEvent::ShortcutOverride: {
        // Claim the viewer's bindings before Qt dispatches menu shortcuts.
        // The corresponding KeyPress will go through the same map once.
        const auto key = static_cast<QKeyEvent *>(event)->keyCombination();
        if (m_shortcuts.actionFor(QKeySequence(key))
            || (m_ui.graphicsView->scrollsManually() && !ViewerShortcuts::scrollDirection(key).isNull())) {
            event->accept();
            return true;
        }
        return false;
    }
    case QEvent::KeyPress:
        return keyPress(*static_cast<QKeyEvent *>(event));
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
        return mousePress(*static_cast<QMouseEvent *>(event));
    case QEvent::ContextMenu:
        if (std::exchange(m_pendingClick, false)) {
            if (auto *action = m_shortcuts.actionFor(QMouseValue({}, Qt::RightButton, 0)))
                action->trigger();
        }
        return true;
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        touch(*static_cast<QTouchEvent *>(event));
        event->accept();
        return true;
    default:
        return false;
    }
}

void ViewerInput::touch(const QTouchEvent &event)
{
    auto *view = m_ui.graphicsView;
    const auto &points = event.points();
    if (event.type() == QEvent::TouchCancel || points.isEmpty()) {
        if (m_touch.scaling)
            view->setTransform(m_touch.transform);
        m_touch = {};
        m_twoFingerTap.invalidate();
        return;
    }
    const auto &first = points.first();
    if (event.type() == QEvent::TouchBegin) {
        m_touch = {};
        m_touch.scroll = {view->horizontalScrollBar()->value(), view->verticalScrollBar()->value()};
        m_touch.transform = view->transform();
    } else if (!m_touch.count) {
        return; // A cancelled gesture may still deliver releases.
    }
    m_touch.count = qMax(m_touch.count, int(points.size()));
    const auto start = first.pressPosition();
    const auto end = first.position();
    const auto delta = end - start;
    const QRectF middle(view->width() * 0.25, view->height() * 0.25,
                        view->width() * 0.5, view->height() * 0.5);
    if (event.type() == QEvent::TouchUpdate && middle.contains(start)) {
        if (m_touch.count == 1) {
            view->horizontalScrollBar()->setValue(m_touch.scroll.x() - qRound(delta.x()));
            view->verticalScrollBar()->setValue(m_touch.scroll.y() - qRound(delta.y()));
        } else if (m_touch.count == 2 && points.size() == 2) {
            const auto &last = points.last();
            const QLineF initial(start, last.pressPosition());
            const QLineF current(end, last.position());
            if (initial.isNull() || current.isNull())
                return;
            const auto movement = delta - (last.position() - last.pressPosition());
            if (m_touch.scaling || QPointF::dotProduct(movement, movement) > 1000) {
                m_touch.scaling = true;
                const auto scale = current.length() / initial.length();
                auto transform = m_touch.transform;
                view->setTransform(transform.scale(scale, scale).rotate(current.angleTo(initial)));
            }
        }
    }
    if (event.type() != QEvent::TouchEnd)
        return;

    const auto gesture = std::exchange(m_touch, {});
    const bool bottom = end.y() > view->height() * 0.75;
    if (gesture.count == 2 && !gesture.scaling && delta.manhattanLength() <= 30) {
        if (m_twoFingerTap.isValid() && m_twoFingerTap.elapsed() <= QApplication::doubleClickInterval()) {
            view->resetViewportFactors();
            m_twoFingerTap.invalidate();
        } else {
            m_twoFingerTap.start();
        }
        return;
    }
    m_twoFingerTap.invalidate();
    if (gesture.count == 1 && bottom) {
        if (delta.x() > 30)
            m_ui.actionTurnPageOnLeft->trigger();
        else if (delta.x() < -30)
            m_ui.actionTurnPageOnRight->trigger();
    } else if (gesture.count == 2 && !gesture.scaling) {
        if (delta.y() < -30 && end.y() < view->height() * 0.25)
            m_ui.actionFullscreen->trigger();
        else if (delta.x() > 30 && bottom)
            m_ui.actionNextOnePage->trigger();
        else if (delta.x() < -30 && bottom)
            m_ui.actionPrevOnePage->trigger();
    }
}
