#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTransform>

namespace Ui { class MainWindow; }
class ViewerShortcuts;
class QKeyEvent;
class QMouseEvent;
class QTouchEvent;
class QWheelEvent;

// A right click, a chord and a wheel gesture can share a button press.
// Keep the decision and the touch sequence local to the same window.
class ViewerInput final : public QObject
{
public:
    ViewerInput(Ui::MainWindow &ui, ViewerShortcuts &shortcuts);
    void attach();
    bool wheel(QWheelEvent &event);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void keyPress(const QKeyEvent &event);
    bool mousePress(const QMouseEvent &event);
    void touch(const QTouchEvent &event);

    Ui::MainWindow &m_ui;
    ViewerShortcuts &m_shortcuts;
    bool m_pendingClick = false;
    struct {
        int count = 0;
        QPoint scroll;
        QTransform transform;
        bool scaling = false;
    } m_touch;
    QElapsedTimer m_twoFingerTap;
};
