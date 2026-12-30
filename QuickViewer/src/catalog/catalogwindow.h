#pragma once

#include <QMenu>
#include <QWidget>
#include "volumeitemmodel.h"

class ThumbnailManager;
namespace Ui {
class CatalogWindow;
class MainWindow;
}

class CatalogWindow : public QWidget
{
    Q_OBJECT
public:
    CatalogWindow(QWidget *parent, Ui::MainWindow &actions, ThumbnailManager &manager,
                  ViewerProfile::Catalog &settings);
    ~CatalogWindow() override;
    void resetViewMode();
    void setAsToplevelWindow();
    void setAsInnerWidget();
    bool isCatalogSearching() const;
    void searchByWord();
    void refreshTagBar();

public slots:
    void onFolderViewButton_clicked();
    void onManageCatalogButton_clicked();
    void onLineEdit_editingFinished();
    void on_itemDoubleClicked(const QModelIndex &index);

signals:
    void openVolume(QString path);
    void closed();

protected:
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    CatalogFilter filter() const;
    QStringList getTagWords() const;
    void resetTagButtons(const QStringList &buttons, const QStringList &checks);
    void initTagButtons();
    void refreshCatalog();
    void updateCount();
    void updateSearchHint();
    void manageCatalogs(QDropEvent *drop = nullptr);

    Ui::CatalogWindow *ui;
    ThumbnailManager &m_manager;
    ViewerProfile::Catalog &m_settings;
    QMenu m_folderViewMenu;
    VolumeItemModel m_itemModel;
};
