#include "destinationactions.h"
#include "pagemanager.h"
#include "ui_mainwindow.h"
#include "viewershortcuts.h"
#include <QtWidgets>
#include <QtConcurrent>

using FileOperator::Mode;
using FileOperator::Failure;

DestinationActions::DestinationActions(QWidget *owner, Ui::MainWindow &ui, ViewerShortcuts &shortcuts,
                                       PageManager &pages, QStringList &folders)
    : QObject(owner), m_owner(owner), m_ui(ui), m_pages(pages), m_folders(folders)
{
    const auto populate = [&](QMenu *menu, auto &actions, Mode mode) {
        const auto id = mode == Mode::Copy ? QStringLiteral("actionCopyToFolder") : QStringLiteral("actionMoveToFolder");
        auto *before = menu->actions().first();
        menu->setToolTipsVisible(true);
        for (int i = 0; i < count; ++i) {
            auto *action = actions[i] = new QAction(menu);
            action->setObjectName(id + QString::number(i + 1));
            action->setAutoRepeat(false);
            menu->insertAction(before, action);
            connect(action, &QAction::triggered, this, [this, i, mode] { start(i, mode); });
        }
    };
    populate(ui.menuCopyTo, m_copy, Mode::Copy);
    populate(ui.menuMoveTo, m_move, Mode::Move);
    bindShortcuts(shortcuts);
    connect(&pages, &PageManager::volumeChanged, this, &DestinationActions::updateEnabled);
    updateLabels();
}

DestinationActions::~DestinationActions()
{
    if (m_job)
        m_job->waitForFinished();
}

void DestinationActions::bindShortcuts(ViewerShortcuts &shortcuts) const
{
    const auto group = tr("Destination folders");
    for (int i = 0; i < count; ++i) {
        for (auto *action : {m_copy[i], m_move[i]}) {
            shortcuts.keys.registAction(action->objectName(), action, group);
            shortcuts.mouse.registAction(action->objectName(), action, group);
        }
    }
}

void DestinationActions::updateLabels()
{
    for (int i = 0; i < count; ++i) {
        const auto path = m_folders.value(i);
        const auto leaf = QDir(path).dirName();
        const auto title = leaf.isEmpty() ? QDir::toNativeSeparators(path) : leaf;
        for (auto *action : {m_copy[i], m_move[i]}) {
            action->setVisible(!path.isEmpty());
            action->setText(QStringLiteral("%1   %2").arg(i + 1).arg(QString(title).replace('&', "&&")));
            const auto shortcut = action == m_copy[i] ? tr("Copy to folder %1") : tr("Move to folder %1");
            action->setIconText(shortcut.arg(i + 1) + (path.isEmpty() ? QString() : " — " + title));
            action->setToolTip(QDir::toNativeSeparators(path));
        }
    }
    updateEnabled();
}

void DestinationActions::updateEnabled()
{
    const bool ready = !m_job && m_pages.isFolder() && m_pages.size();
    for (int i = 0; i < count; ++i) {
        const bool enabled = ready && !m_folders.value(i).isEmpty();
        m_copy[i]->setEnabled(enabled);
        m_move[i]->setEnabled(enabled);
    }
}

void DestinationActions::configure()
{
    QDialog dialog(m_owner);
    dialog.setObjectName("destinationDialog");
    dialog.setWindowTitle(tr("Destination folders"));
    auto *layout = new QGridLayout(&dialog);
    auto *hint = new QLabel(tr("Assign shortcuts in Key Config. Existing files are kept and duplicate names are numbered."), &dialog);
    hint->setWordWrap(true);
    layout->addWidget(hint, 0, 0, 1, 3);
    std::array<QLineEdit *, count> fields;
    for (int i = 0; i < count; ++i) {
        auto *field = fields[i] = new QLineEdit(QDir::toNativeSeparators(m_folders.value(i)), &dialog);
        field->setObjectName(QStringLiteral("destination%1").arg(i + 1));
        field->setClearButtonEnabled(true);
        auto *label = new QLabel(tr("Folder %1").arg(i + 1), &dialog);
        label->setBuddy(field);
        auto *browse = new QPushButton(tr("Browse…"), &dialog);
        browse->setAutoDefault(false);
        connect(browse, &QPushButton::clicked, &dialog, [this, field, &dialog] {
            const auto path = QFileDialog::getExistingDirectory(&dialog, dialog.windowTitle(),
                field->text().isEmpty() ? m_pages.realVolumePath() : QDir::fromNativeSeparators(field->text()));
            if (!path.isEmpty())
                field->setText(QDir::toNativeSeparators(path));
        });
        layout->addWidget(label, i + 1, 0);
        layout->addWidget(field, i + 1, 1);
        layout->addWidget(browse, i + 1, 2);
    }
    layout->setColumnStretch(1, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons, count + 1, 0, 1, 3);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        QStringList selected;
        for (auto *field : fields) {
            const auto path = QDir::fromNativeSeparators(field->text().trimmed());
            if (!path.isEmpty() && !QDir::isAbsolutePath(path)) {
                QMessageBox::warning(&dialog, dialog.windowTitle(), tr("Enter an absolute folder path or leave the field empty."));
                field->setFocus();
                return;
            }
            selected.append(path.isEmpty() ? QString() : QDir::cleanPath(path));
        }
        while (!selected.isEmpty() && selected.last().isEmpty())
            selected.removeLast();
        m_folders = std::move(selected);
        updateLabels();
        dialog.accept();
    });
    dialog.resize(640, dialog.sizeHint().height());
    dialog.exec();
}

void DestinationActions::start(int slot, Mode mode)
{
    const auto *volume = m_pages.currentVolume();
    if (m_job || !volume || !volume->directory() || !m_pages.currentPageCount() || m_folders.value(slot).isEmpty())
        return;

    const auto &versions = volume->directory()->listing().versions;
    const auto entry = versions.constFind(m_pages.currentPageName());
    if (entry == versions.cend())
        return;
    const auto root = m_pages.realVolumePath();
    const FileOperator::Transfer request{mode, QDir::fromNativeSeparators(m_pages.currentPagePath()),
                                         m_folders.at(slot), entry.value()};
    m_job = new QFutureWatcher<FileOperator::Result>(this);
    updateEnabled();
    connect(m_job, &QFutureWatcher<FileOperator::Result>::finished, this, [this, request, root] {
        const auto result = m_job->result();
        m_job->deleteLater();
        m_job = nullptr;
        updateEnabled();
        if (result.failure == Failure::None && request.mode == Mode::Move && m_pages.realVolumePath() == root)
            m_pages.reloadVolumeAfterRemoveImage();
        showResult(request, result);
    });
    m_job->setFuture(QtConcurrent::task([request] { return FileOperator::transfer(request); }).withPriority(-1).spawn());
}

void DestinationActions::showResult(const FileOperator::Transfer &request, const FileOperator::Result &result)
{
    QString message;
    switch (result.failure) {
    case Failure::Changed:
        message = tr("The source file changed or is no longer available.");
        break;
    case Failure::InvalidFolder:
        message = tr("The destination folder is unavailable.");
        break;
    case Failure::SameFolder:
        message = tr("The image is already in this folder.");
        break;
    case Failure::FileError:
        message = result.error;
        break;
    case Failure::None:
        message = (request.mode == Mode::Copy ? tr("Copied to %1") : tr("Moved to %1"))
                      .arg(QDir::toNativeSeparators(result.destination));
        if (m_ui.statusBar->isVisible())
            m_ui.statusBar->showMessage(message, 3000);
        else
            QToolTip::showText(m_owner->mapToGlobal(QPoint(24, 48)),
                               QStringLiteral("<span>%1</span>").arg(message.toHtmlEscaped()), m_owner, {}, 3000);
        return;
    }
    QMessageBox error(QMessageBox::Warning, tr("Destination folders"), {}, QMessageBox::Ok, m_owner);
    error.setTextFormat(Qt::PlainText);
    error.setText(message);
    error.setInformativeText(QDir::toNativeSeparators(request.source) + "\n→ " + QDir::toNativeSeparators(request.folder));
    error.exec();
}
