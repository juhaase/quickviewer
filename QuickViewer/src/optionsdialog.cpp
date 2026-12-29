#include "optionsdialog.h"
#include "ui_optionsdialog.h"
#include "qvapplication.h"
#include "imageview.h"
#include "pagemanager.h"

class SamplePageContent : public PageContentProtocol, public PageManagerProtocol
{
public:
    SamplePageContent()
        : m_size(20)
        , m_currentPage(10)
        , m_volumePath("C:\\SampleBook")
    {
        const QImage preview(1000, 1200, QImage::Format_RGB32);
        for (const auto &name : {"page11.jpg", "page12.jpg"}) {
            auto &page = m_pages.emplace_back(nullptr, nullptr,
                ImageContent(preview, name, preview.size(), {}, 1234567));
            page.DrawScale = 0.5;
        }
    }
    int size() { return m_size; }
    int currentPage() { return m_currentPage; }
    QString volumePath() { return m_volumePath; }
    DisplayPages *pages() override { return &m_pages; }
    QString currentPagePath() override {
        return QString("%1\\%2")
            .arg(m_volumePath)
            .arg("page11.jpg");
    }

private:
    int m_size;
    int m_currentPage;
    QString m_volumePath;
    DisplayPages m_pages;
};

OptionsDialog::OptionsDialog(QWidget *parent)
    : QDialog(parent)
    , m_profile(qApp->profile())
    , ui(new Ui::OptionsDialog)
    , m_sample(new SamplePageContent)
    , m_imageString(m_profile)
{
    ui->setupUi(this);
    m_imageString.initialize(m_sample.data(), m_sample.data());
#ifndef Q_OS_WIN
    ui->checkBoxUseDirect2D->setVisible(false);
#endif
    m_slideShowWait = m_profile.slideshow.intervalMs;
    m_maxVolumesCache = m_profile.cache.volumes;
    m_backgroundColor = m_profile.view.background;
    m_backgroundColor2 = m_profile.view.alternateBackground;
    m_useCheckeredPattern = m_profile.view.checkered;

    ui->spinSlideshow->setValue(m_slideShowWait);
    ui->spinVolumes->setValue(m_maxVolumesCache);
    ui->spinImages->setValue(m_profile.cache.images);
    ui->spinMaxTextureSize->setValue(m_profile.decode.textureLimit);
    ui->checkBoxCheckeredPattern->setChecked(m_useCheckeredPattern);
    ui->checkBoxUseFastDctForJPEG->setChecked(m_profile.decode.fastDct);
    ui->checkBoxExtractSolidToTemporary->setChecked(m_profile.decode.extractSolid);
    ui->checkBoxProhibitMultipleRunning->setChecked(m_profile.ui.singleInstance);
    ui->checkBoxUseDirect2D->setChecked(m_profile.ui.direct2D);
    ui->checkBoxSlideshowRandomly->setChecked(m_profile.slideshow.random);

    ui->checkBoxHideMenuBarParmanently->setChecked(m_profile.window.hideMenuBarPermanently);
    ui->checkBoxHideToolBarParmanently->setChecked(m_profile.window.hideToolBarPermanently);
    ui->checkBoxHidePageBarParmanently->setChecked(m_profile.window.hidePageBarPermanently);

    ui->checkBoxHideMenuBarInFullscreen->setChecked(m_profile.window.hideMenuBarInFullscreen);
    ui->checkBoxHideToolBarInFullscreen->setChecked(m_profile.window.hideToolBarInFullscreen);
    ui->checkBoxHidePageBarInFullscreen->setChecked(m_profile.window.hidePageBarInFullscreen);
    ui->checkBoxHideScrollBarInFullscreen->setChecked(m_profile.window.hideScrollBarInFullscreen);
    ui->checkBoxDontShrinkForLargeImage->setChecked(m_profile.decode.dontShrink);

    ui->checkBoxTopWindowWhenRunWithAssoc->setChecked(m_profile.window.raiseOnOpen);
    ui->checkBoxTopWindowWhenDropped->setChecked(m_profile.window.raiseOnDrop);

    resetColorButton(ui->btnColorSelect, m_backgroundColor);
    resetColorButton(ui->btnColorSelect2, m_backgroundColor2);
    resetColorBox();

    // Caption Formats
    ui->labelFormatUsage->setText(m_imageString.getFormatUsage());
    ui->labelFormatUsage->setVisible(false);

    ui->lineEditWindowTitleUserStyle->setText(m_profile.window.titleFormat);
    ui->labelWindowTitleSample->setText(m_imageString.formatString(m_profile.window.titleFormat));
    if(m_profile.window.titleFormat == QV_WINDOWTITLE_FORMAT) {
        ui->radioButtonWindowTitleNormalStyle->setChecked(true);
    } else if(m_profile.window.titleFormat == IRFANVIEW_WINDOWTITLE_FORMAT) {
        ui->radioButtonWindowTitleIrfanViewStyle->setChecked(true);
    } else {
        ui->radioButtonWindowTitleUserDefined->setChecked(true);
    }
    if(!ui->radioButtonWindowTitleUserDefined->isChecked())
        ui->lineEditWindowTitleUserStyle->setEnabled(false);

    ui->lineEditStatusBarUserStyle->setText(m_profile.window.statusFormat);
    ui->labelStatusBarSample->setText(m_imageString.formatString(m_profile.window.statusFormat));
    if(m_profile.window.statusFormat == QV_STATUSBAR_FORMAT)
        ui->radioButtonStatusBarNormalStyle->setChecked(true);
    else if(m_profile.window.statusFormat == IRFANVIEW_STATUSBAR_FORMAT)
        ui->radioButtonStatusBarIrfanViewStyle->setChecked(true);
    else
        ui->radioButtonStatusBarUserDefined->setChecked(true);
    if(!ui->radioButtonStatusBarUserDefined->isChecked())
        ui->lineEditStatusBarUserStyle->setEnabled(false);


    ui->comboBoxHowToLoadSVG->setCurrentText(m_profile.decode.svg);
    ui->comboBoxThemeSelector->setCurrentText(m_profile.ui.theme);
}

OptionsDialog::~OptionsDialog() = default;

void OptionsDialog::reflectResults()
{
    m_profile.slideshow.intervalMs = ui->spinSlideshow->value();
    m_profile.cache.volumes = ui->spinVolumes->value();
    m_profile.cache.images = ui->spinImages->value();
    m_profile.decode.textureLimit = ui->spinMaxTextureSize->value();
    m_profile.view.background = m_backgroundColor;
    m_profile.view.alternateBackground = m_backgroundColor2;
    m_profile.view.checkered = m_useCheckeredPattern;
    m_profile.decode.fastDct = ui->checkBoxUseFastDctForJPEG->isChecked();
    m_profile.decode.extractSolid = ui->checkBoxExtractSolidToTemporary->isChecked();
    m_profile.ui.singleInstance = ui->checkBoxProhibitMultipleRunning->isChecked();
    m_profile.ui.direct2D = ui->checkBoxUseDirect2D->isChecked();
    m_profile.slideshow.random = ui->checkBoxSlideshowRandomly->isChecked();

    m_profile.window.hideMenuBarPermanently = ui->checkBoxHideMenuBarParmanently->isChecked();
    m_profile.window.hideToolBarPermanently = ui->checkBoxHideToolBarParmanently->isChecked();
    m_profile.window.hidePageBarPermanently = ui->checkBoxHidePageBarParmanently->isChecked();

    m_profile.window.hideMenuBarInFullscreen = ui->checkBoxHideMenuBarInFullscreen->isChecked();
    m_profile.window.hideToolBarInFullscreen = ui->checkBoxHideToolBarInFullscreen->isChecked();
    m_profile.window.hidePageBarInFullscreen = ui->checkBoxHidePageBarInFullscreen->isChecked();
    m_profile.window.hideScrollBarInFullscreen = ui->checkBoxHideScrollBarInFullscreen->isChecked();
    m_profile.decode.dontShrink = ui->checkBoxDontShrinkForLargeImage->isChecked();

    m_profile.window.raiseOnOpen = ui->checkBoxTopWindowWhenRunWithAssoc->isChecked();
    m_profile.window.raiseOnDrop = ui->checkBoxTopWindowWhenDropped->isChecked();

    if(ui->radioButtonWindowTitleNormalStyle->isChecked())
        m_profile.window.titleFormat = QV_WINDOWTITLE_FORMAT;
    else if(ui->radioButtonWindowTitleIrfanViewStyle->isChecked())
        m_profile.window.titleFormat = IRFANVIEW_WINDOWTITLE_FORMAT;
    else
        m_profile.window.titleFormat = ui->lineEditWindowTitleUserStyle->text();

    if(ui->radioButtonStatusBarNormalStyle->isChecked())
        m_profile.window.statusFormat = QV_STATUSBAR_FORMAT;
    else if(ui->radioButtonStatusBarIrfanViewStyle->isChecked())
        m_profile.window.statusFormat = IRFANVIEW_STATUSBAR_FORMAT;
    else
        m_profile.window.statusFormat = ui->lineEditStatusBarUserStyle->text();

    m_profile.decode.setSvg(ui->comboBoxHowToLoadSVG->currentText());
    qApp->setUiTheme(ui->comboBoxThemeSelector->currentText());
}

void OptionsDialog::resetColorButton(QPushButton* btn, QColor color)
{
    QPixmap pix(16, 16);
    pix.fill(color);
    QIcon icon(pix);
    btn->setIcon(icon);
}

void OptionsDialog::resetColorBox()
{
    QPixmap pattern(48, 48);
    QBrush brush;
    if(!m_useCheckeredPattern) {
        brush = QBrush(m_backgroundColor, Qt::SolidPattern);

        ui->labelColor2->setEnabled(false);
        ui->btnColorSelect2->setEnabled(false);
    } else {
        QPixmap pix(16, 16);
        pix.fill(m_backgroundColor);
        QPainter paint(&pix);
        QBrush brush2(m_backgroundColor2, Qt::SolidPattern);
        paint.fillRect(QRect(0, 0, 8, 8), brush2);
        paint.fillRect(QRect(8, 8, 8, 8), brush2);
        brush = QBrush(pix);

        ui->labelColor2->setEnabled(true);
        ui->btnColorSelect2->setEnabled(true);
    }
    QPainter paint(&pattern);
    paint.fillRect(QRect(0, 0, 48, 48), brush);
    ui->labelBgSample->setPixmap(pattern);
}

void OptionsDialog::resetWindowTitleSample()
{
    QString format;
    format = ui->radioButtonWindowTitleNormalStyle->isChecked()    ? QV_WINDOWTITLE_FORMAT
           : ui->radioButtonWindowTitleIrfanViewStyle->isChecked() ? IRFANVIEW_WINDOWTITLE_FORMAT
           : ui->lineEditWindowTitleUserStyle->text();
    ui->labelWindowTitleSample->setText(m_imageString.formatString(format));

}

void OptionsDialog::resetStatusbarSample()
{
    QString format;
    format = ui->radioButtonStatusBarNormalStyle->isChecked()    ? QV_STATUSBAR_FORMAT
           : ui->radioButtonStatusBarIrfanViewStyle->isChecked() ? IRFANVIEW_STATUSBAR_FORMAT
           : ui->lineEditStatusBarUserStyle->text();
    ui->labelStatusBarSample->setText(m_imageString.formatString(format));
}

void OptionsDialog::onBtnColorSelect_clicked()
{
    QColorDialog dialog(this);
    dialog.setCurrentColor(m_backgroundColor);
    if(dialog.exec() == QDialog::Accepted) {
        m_backgroundColor = dialog.currentColor();
        resetColorButton(ui->btnColorSelect, m_backgroundColor);
        resetColorBox();
    }
}

void OptionsDialog::onBtnColorSelect2_clicked()
{
    QColorDialog dialog(this);
    dialog.setCurrentColor(m_backgroundColor2);
    if(dialog.exec() == QDialog::Accepted) {
        m_backgroundColor2 = dialog.currentColor();
        resetColorButton(ui->btnColorSelect2, m_backgroundColor2);
        resetColorBox();
    }
}

void OptionsDialog::onCheckBoxCheckeredPattern_clicked(bool enabled)
{
    m_useCheckeredPattern = enabled;
    resetColorBox();
}

void OptionsDialog::onRadioButtonWindowTitle_triggered(bool)
{
    resetWindowTitleSample();
    ui->lineEditWindowTitleUserStyle->setEnabled(ui->radioButtonWindowTitleUserDefined->isChecked());
}

void OptionsDialog::onRadioButtonStatusBar_triggered(bool)
{
    resetStatusbarSample();
    ui->lineEditStatusBarUserStyle->setEnabled(ui->radioButtonStatusBarUserDefined->isChecked());
}

void OptionsDialog::onLineEditWindowTitleUserStyle_textEdited(QString text)
{
    resetWindowTitleSample();
}

void OptionsDialog::onLineEditStatusBarUserStyle_textEdited(QString text)
{
    resetStatusbarSample();
}

void OptionsDialog::onCheckBoxShowUsage_clicked(bool enabled)
{
    ui->labelFormatUsage->setVisible(enabled);
}
