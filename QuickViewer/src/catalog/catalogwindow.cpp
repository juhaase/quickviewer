#include "catalogwindow.h"

#include <QtWidgets>
#include "flowlayout.h"
#include "managedatabasedialog.h"
#include "thumbnailmanager.h"
#include "ui_catalogwindow.h"
#include "ui_mainwindow.h"

CatalogWindow::CatalogWindow(QWidget *parent, Ui::MainWindow &actions, ThumbnailManager &manager,
                             ViewerProfile::Catalog &settings)
    : QWidget(parent)
    , ui(new Ui::CatalogWindow)
    , m_manager(manager)
    , m_settings(settings)
    , m_folderViewMenu(this)
    , m_itemModel(this, settings)
{
    ui->setupUi(this);
#ifdef Q_OS_MACOS
    ui->menuBar->setNativeMenuBar(false);
#endif
    ui->volumeList->setModel(&m_itemModel);
    connect(ui->searchCombo, &QComboBox::currentTextChanged, this, &CatalogWindow::searchByWord);
    connect(ui->searchCombo->lineEdit(), &QLineEdit::editingFinished, this, &CatalogWindow::onLineEdit_editingFinished);
    updateSearchHint();

    ui->tagFrame->setVisible(settings.showTagBar);
    auto *layout = new FlowLayout;
    layout->setContentsMargins(2, 2, 2, 2);
    ui->tagFrame->setLayout(layout);
    ui->statusBar->addPermanentWidget(ui->statusLabel);

    ui->menu_View->addAction(actions.actionShowTagBar);
    ui->menu_View->addAction(actions.actionCatalogIconLongText);
    ui->menu_View->addAction(actions.actionCatalogTitleWithoutOptions);
    ui->menu_View->addAction(actions.actionSearchTitleWithOptions);

    // Keep the panel's translated labels but route both menus through
    // the same exclusive action group, even after the panel is reopened.
    auto bind = [this](QAction *local, QAction *main) {
        m_folderViewMenu.addAction(local);
        connect(local, &QAction::triggered, main, &QAction::trigger);
    };
    bind(ui->actionFolderViewList, actions.actionCatalogViewList);
    bind(ui->actionFolderViewIcon, actions.actionCatalogViewIcon);
    bind(ui->actionFolderViewIconNoText, actions.actionCatalogViewIconNoText);
    refreshCatalog();
    resetViewMode();
}

CatalogWindow::~CatalogWindow()
{
    delete ui;
}

void CatalogWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        ui->retranslateUi(this);
        updateSearchHint();
        updateCount();
    }
}

void CatalogWindow::updateSearchHint()
{
    ui->searchCombo->lineEdit()->setPlaceholderText(tr("Field the search term and press enter key to search by the title.", "Gray text that prompts a keyword search of Volume"));
}

void CatalogWindow::resetViewMode()
{
    const auto mode = m_settings.viewMode;
    ui->actionFolderViewList->setChecked(mode == qvEnums::List);
    ui->actionFolderViewIcon->setChecked(mode == qvEnums::Icon);
    ui->actionFolderViewIconNoText->setChecked(mode == qvEnums::IconNoText);

    auto *list = ui->volumeList;
    list->setViewMode(mode == qvEnums::List ? QListView::ListMode : QListView::IconMode);
    list->setResizeMode(QListView::Adjust);
    list->setTextElideMode(m_settings.iconLongText ? Qt::ElideRight : Qt::ElideNone);
    list->setGridSize(m_itemModel.cellSize());
    list->setUniformItemSizes(true);
    m_itemModel.refreshAppearance();
}

void CatalogWindow::setAsToplevelWindow()
{
    ui->menuBar->setVisible(true);
    ui->statusLabel->setWordWrap(false);
}

void CatalogWindow::setAsInnerWidget()
{
    ui->menuBar->setVisible(false);
    ui->statusLabel->setWordWrap(true);
    ui->searchCombo->setFocus();
}

bool CatalogWindow::isCatalogSearching() const
{
    return ui->searchCombo->hasFocus();
}

void CatalogWindow::resetTagButtons(const QStringList &buttons, const QStringList &checks)
{
    auto *layout = ui->tagFrame->layout();
    while (auto *item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const auto &name : buttons) {
        auto *button = new QPushButton(name);
        button->setCheckable(true);
        button->setChecked(checks.contains(name));
        connect(button, &QPushButton::clicked, this, &CatalogWindow::searchByWord);
        layout->addWidget(button);
    }
}

void CatalogWindow::initTagButtons()
{
    QStringList buttons;
    if (m_settings.showTagBar) {
        const auto tags = m_manager.tagsByCount();
        for (const auto &tag : tags) {
            buttons << tag.name;
            if (buttons.size() == 8)
                break;
        }
    }
    resetTagButtons(buttons, {});
}

QStringList CatalogWindow::getTagWords() const
{
    QStringList result;
    auto *layout = ui->tagFrame->layout();
    for (int i = 0; i < layout->count(); ++i) {
        auto *button = qobject_cast<QPushButton *>(layout->itemAt(i)->widget());
        if (button && button->isChecked())
            result << button->text();
    }
    return result;
}

void CatalogWindow::refreshTagBar()
{
    ui->tagFrame->setVisible(m_settings.showTagBar);
    initTagButtons();
    searchByWord();
}

CatalogFilter CatalogWindow::filter() const
{
    const auto text = ui->searchCombo->currentText() + ' ' + getTagWords().join(' ');
    return {text.trimmed(), m_settings.searchTitleWithOptions};
}

void CatalogWindow::refreshCatalog()
{
    initTagButtons();
    m_itemModel.setVolumes(m_manager.volumes(), filter());
    updateCount();
}

void CatalogWindow::searchByWord()
{
    m_itemModel.setFilter(filter());
    updateCount();
}

void CatalogWindow::updateCount()
{
    if (m_itemModel.total() == 0) {
        ui->statusLabel->setText(tr("Drop picture folder here and create a catalog.", "Status bar text briefly explaining how to use CatalogWindow"));
        return;
    }
    ui->statusLabel->setText(tr("(%1/%2) volume display.", "Text of the status bar showing [the number of hits]/[total number] of Volume")
                             .arg(m_itemModel.rowCount()).arg(m_itemModel.total()));
}

void CatalogWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void CatalogWindow::dropEvent(QDropEvent *event)
{
    manageCatalogs(event);
}

void CatalogWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (!isWindow())
        m_settings.width = event->size().width();
}

void CatalogWindow::onFolderViewButton_clicked()
{
    auto *button = ui->folderViewButton;
    m_folderViewMenu.exec(button->mapToGlobal(QPoint(0, button->height())));
}

void CatalogWindow::onManageCatalogButton_clicked()
{
    manageCatalogs();
}

void CatalogWindow::manageCatalogs(QDropEvent *drop)
{
    ManageDatabaseDialog dialog(this);
    dialog.setThumbnailManager(&m_manager);
    if (drop)
        dialog.dropEvent(drop);
    dialog.exec();
    refreshCatalog();
}

void CatalogWindow::onLineEdit_editingFinished()
{
    searchByWord();
}

void CatalogWindow::on_itemDoubleClicked(const QModelIndex &index)
{
    const auto *volume = m_itemModel.volume(index);
    if (!volume)
        return;
    const auto path = volume->path;
    if (m_settings.showTagBar) {
        QStringList labels;
        for (const auto &tag : m_manager.tagsForVolume(volume->id))
            labels << tag.name;
        resetTagButtons(labels, getTagWords());
    }
    emit openVolume(path);
}

void CatalogWindow::closeEvent(QCloseEvent *event)
{
    QWidget::closeEvent(event);
    emit closed();
}
