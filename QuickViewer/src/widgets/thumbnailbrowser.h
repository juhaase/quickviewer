#pragma once

#include "pagethumbnails.h"

class QDialog;
class QFrame;
class QLabel;
class QListView;
class QWidget;

class ThumbnailBrowser final : public QObject
{
public:
    ThumbnailBrowser(PageManager &pages, QWidget *owner);
    void showGrid(const QString &title);
    void preview(int row, QPoint anchor);
    void dismissPreview();

private:
    void createGrid();
    void selectCurrent();
    void updatePreview();

    PageManager &m_pages;
    QWidget *m_owner;
    PageThumbnails m_model;
    QDialog *m_dialog = nullptr;
    QListView *m_grid = nullptr;
    QFrame *m_popup = nullptr;
    QLabel *m_image = nullptr;
    QLabel *m_caption = nullptr;
    int m_preview = -1;
};
