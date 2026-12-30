#ifndef BRIGHTNESSWINDOW_H
#define BRIGHTNESSWINDOW_H

#include <QtWidgets>
#include "imageview.h"


namespace Ui {
class BrightnessWindow;
}

class BrightnessWindow : public QWidget
{
    Q_OBJECT

public:
    explicit BrightnessWindow(QWidget *parent);
    ~BrightnessWindow();
    float sliderToFloat(int value);
    int floatToSlider(float value);
    void setImageView(ImageView* imageView);
    void resetSliders();

protected:
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

signals:
    void closed();
    void brightnessChanged(ImageRetouch value);

public slots:
    void onSliderBrightness_valueChanged(int value);
    void onSliderContrast_valueChanged(int value);
    void onSliderGamma_valueChanged(int value);
    void onLineBrightness_textChanged(QString text);
    void onLineContrast_textChanged(QString text);
    void onLineGamma_textChanged(QString text);
    void onResetButton_clicked();

private:
    Ui::BrightnessWindow *ui;
    ImageView* m_imageView;
    ImageRetouch m_retouchParams;
    bool ignoreTextChange;
};

#endif // BRIGHTNESSWINDOW_H
