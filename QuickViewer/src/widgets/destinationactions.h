#pragma once

#include <QCoreApplication>
#include <QFutureWatcher>
#include <array>
#include "fileoperator.h"

namespace Ui { class MainWindow; }
class ViewerShortcuts;
class PageManager;
class QAction;
class QWidget;

// Slots are permanent shortcut identities. Changing a folder changes the
// destination, without rebinding a key or storing paths in shortcut IDs.
class DestinationActions final : public QObject
{
    Q_DECLARE_TR_FUNCTIONS(MainWindow)
public:
    DestinationActions(QWidget *owner, Ui::MainWindow &ui, ViewerShortcuts &shortcuts,
                       PageManager &pages, QStringList &folders);
    ~DestinationActions() override;
    void configure();
    void bindShortcuts(ViewerShortcuts &shortcuts) const;
    void updateLabels();

private:
    void updateEnabled();
    void start(int slot, FileOperator::Mode mode);
    void showResult(const FileOperator::Transfer &request, const FileOperator::Result &result);

    static constexpr int count = 8;
    QWidget *m_owner;
    Ui::MainWindow &m_ui;
    PageManager &m_pages;
    QStringList &m_folders;
    std::array<QAction *, count> m_copy, m_move;
    QFutureWatcher<FileOperator::Result> *m_job = nullptr;
};
