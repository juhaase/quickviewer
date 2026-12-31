// Adapted from qactionmanager, Copyright (c) 2017, KATO Kanryu.
// BSD-2-Clause, see ../qactionmanager/LICENSE.
#pragma once

#include "qactionmanager.h"
#include "ui_keyconfigdialog.h"
#include <functional>

// Both editors work on a private copy. Save and OK commit the entire edit,
// so moving a shortcut between actions never leaves a half-written profile.
template<class Sequence, class Input>
class ShortcutDialog : public QDialog
{
    Q_DECLARE_TR_FUNCTIONS(ShortcutDialog)
public:
    using Manager = QActionManager<Sequence, Input, QAction *>;
    using Commit = std::function<bool(Manager &)>;

    bool savedOnClose() const { return m_savedOnClose; }

    void accept() override
    {
        if (!ui.buttonBox->button(QDialogButtonBox::Ok)->isEnabled())
            return;
        const bool pending = changed();
        if (pending && !save())
            return;
        m_savedOnClose = pending;
        QDialog::accept();
    }

protected:
    ShortcutDialog(Manager &active, QWidget *parent, Commit commit)
        : QDialog(parent), m_edits(active), m_active(active), m_commit(std::move(commit))
    {
        ui.setupUi(this);
        m_saveButton = new QPushButton(tr("Save"), this);
        m_clearButton = new QPushButton(tr("Clear"), this);
        m_saveButton->setObjectName("saveButton");
        m_clearButton->setObjectName("clearButton");
        m_saveButton->setAutoDefault(false);
        m_clearButton->setAutoDefault(false);
        ui.shortcutEdit->setClearButtonEnabled(false);
        const auto position = ui.horizontalLayout->indexOf(ui.resetButton);
        ui.horizontalLayout->insertWidget(position, m_saveButton);
        ui.horizontalLayout->insertWidget(position + 1, m_clearButton);
        QWidget::setTabOrder({ui.recordButton, ui.addSequenceButton, m_saveButton, m_clearButton, ui.resetButton});
        ui.warningLabel->setTextFormat(Qt::PlainText);
        ui.warningLabel->setWordWrap(true);
        m_warningPalette = ui.warningLabel->palette();
        connect(ui.buttonBox, &QDialogButtonBox::accepted, this, &ShortcutDialog::accept);
        connect(ui.buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(m_saveButton, &QPushButton::clicked, this, [this] { save(); });
        connect(m_clearButton, &QPushButton::clicked, this, [this] { edit({}); });
        connect(ui.resetButton, &QPushButton::clicked, this, [this] {
            edit(m_edits.getKeyDefault(selectedAction()));
        });
        connect(ui.buttonBox->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, [this] {
            // Explicitly clear custom bindings on actions with no default.
            for (const auto &name : m_edits.actions().keys())
                m_edits.updateKey(name, m_edits.getKeyDefault(name));
            refreshRows();
            updateState();
        });
        auto *tree = ui.treeWidget;
        tree->sortByColumn(0, Qt::AscendingOrder);
        const auto &groups = active.nameByGroups();
        for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
            if (const auto *action = active.actions().value(it.value())) {
                auto *row = new QTreeWidgetItem(tree, {it.key(), action->iconText()});
                // Translated labels can be identical. Only the action ID is unique.
                row->setData(0, Qt::UserRole, it.value());
            }
        }
        connect(tree, &QTreeWidget::currentItemChanged, this, [this] {
            showSelection();
            updateState();
        });
        refreshRows();
        updateState();
    }

    void edit(const Sequence &sequence)
    {
        ui.shortcutEdit->setText(sequence.toString());
        if (updateBinding(sequence))
            m_beforeTyping = sequence;
    }

    bool updateBinding(Sequence sequence)
    {
        auto *row = ui.treeWidget->currentItem();
        if (!row)
            return false;
        const auto name = selectedAction();
        for (int i = 0; i < sequence.count(); ++i) {
            auto input = sequence[i];
            const auto owner = m_edits.getNameByValue(input);
            if (!owner.isEmpty() && owner != name) {
                const auto *action = m_edits.actions().value(owner);
                rejectInput(tr("Already assigned to %1.").arg(action ? action->iconText() : owner));
                return false;
            }
        }
        m_edits.updateKey(name, sequence);
        updateRow(row);
        updateState();
        return true;
    }

    void rejectInput(const QString &error)
    {
        // A prefix such as the C in Ctrl+ is itself a valid shortcut. Don't
        // leave it in the list if the user moves away from an incomplete edit.
        if (auto *row = ui.treeWidget->currentItem()) {
            m_edits.updateKey(selectedAction(), m_beforeTyping);
            updateRow(row);
        }
        updateState(error);
    }

    void updateState(const QString &error = {})
    {
        const bool pending = error.isEmpty() && changed();
        ui.warningLabel->setPalette(error.isEmpty() ? palette() : m_warningPalette);
        ui.warningLabel->setText(pending ? tr("Unsaved changes. Save keeps this dialog open.") : error);
        ui.buttonBox->button(QDialogButtonBox::Ok)->setEnabled(error.isEmpty());
        m_saveButton->setEnabled(pending);
        m_clearButton->setEnabled(!ui.shortcutEdit->text().isEmpty());
    }

    Ui::KeyConfigDialog ui;

private:
    QString selectedAction() const
    {
        const auto *item = ui.treeWidget->currentItem();
        return item ? item->data(0, Qt::UserRole).toString() : QString();
    }

    void showSelection()
    {
        const auto *item = ui.treeWidget->currentItem();
        ui.shortcutEdit->setEnabled(item);
        ui.resetButton->setEnabled(item);
        ui.recordButton->setEnabled(item);
        ui.frameMouseOptions->setEnabled(item);
        m_beforeTyping = m_edits.getKey(selectedAction());
        ui.shortcutEdit->setText(m_beforeTyping.toString());
    }

    void updateRow(QTreeWidgetItem *row)
    {
        const auto id = row->data(0, Qt::UserRole).toString();
        const auto sequence = m_edits.getKey(id);
        row->setText(2, sequence.toString());
        auto font = ui.treeWidget->font();
        font.setBold(sequence != m_active.getKey(id));
        row->setFont(1, font);
    }

    void refreshRows()
    {
        auto *tree = ui.treeWidget;
        tree->setSortingEnabled(false);
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            updateRow(tree->topLevelItem(i));
        tree->setSortingEnabled(true);
        showSelection();
    }

    bool changed()
    {
        const auto &map = m_edits.keyMaps();
        for (auto it = map.cbegin(); it != map.cend(); ++it) {
            if (m_active.getKey(it.key()) != it.value())
                return true;
        }
        return false;
    }

    bool save()
    {
        if (!m_commit(m_edits)) {
            ui.warningLabel->setPalette(m_warningPalette);
            ui.warningLabel->setText(tr("Could not save shortcuts. Check the settings file or reopen the editor."));
            return false;
        }
        refreshRows();
        updateState();
        ui.warningLabel->setPalette(palette());
        ui.warningLabel->setText(tr("Shortcuts saved."));
        return true;
    }

    Manager m_edits;
    Manager &m_active;
    Commit m_commit;
    Sequence m_beforeTyping;
    QPushButton *m_saveButton;
    QPushButton *m_clearButton;
    QPalette m_warningPalette;
    bool m_savedOnClose = false;
};
