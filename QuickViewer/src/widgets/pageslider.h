#ifndef PAGESLIDER_H
#define PAGESLIDER_H

#include <QSlider>
#include <QTimer>

class PageSlider : public QSlider
{
    Q_OBJECT
public:
    explicit PageSlider(QWidget *parent);

signals:
    void previewRequested(int row, QPoint anchor);
    void previewHidden();

protected:
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void cancelPreview();
    QTimer m_hover;
    QPoint m_anchor;
    int m_row = -1;
};

#endif // PAGESLIDER_H
