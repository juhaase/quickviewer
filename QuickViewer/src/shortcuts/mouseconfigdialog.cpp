// Adapted from qactionmanager, Copyright (c) 2017, KATO Kanryu.
// BSD-2-Clause, see ../qactionmanager/LICENSE.
#include "mouseconfigdialog.h"
#include "ui_keyconfigdialog.h"

MouseConfigDialog::MouseConfigDialog(Manager &active, QWidget *parent, Commit commit)
    : ShortcutDialog(active, parent, std::move(commit))
{
    ui.recordButton->setVisible(false);
    setWindowTitle(tr("Mouse Config", "Title of the dialog to customize the mouse sequences"));
    ui.label->setText(tr("Mouse Sequence:", "Title of LineEdit label to which mouse sequence is input"));
    ui.shortcutEdit->setPlaceholderText(tr("Select the combination of the checks below, press the 'Add Sequence' button", "Placeholder text urging the mouse input setting procedure"));

#ifdef Q_OS_WIN
    ui.checkBoxMeta->setVisible(false);
#endif
#ifdef Q_OS_MAC
    ui.checkBoxMeta->setText(tr("Command", "caption of Command key"));
    ui.checkBoxAlt->setText(tr("Option", "caption of Option key"));
#endif
    auto *header = ui.treeWidget->headerItem();
    header->setText(0, tr("Group", "Group of the Action to be registered with the shortcut key"));
    header->setText(1, tr("Description", "Title of the column that displays the meaning of the action to be registered with the mouse sequence"));
    header->setText(2, tr("Current Mouse Sequence", "Title of the column of the content of the mouse sequence registered for Action"));

    connect(ui.addSequenceButton, &QPushButton::clicked, this, &MouseConfigDialog::onAddSequenceButton_clicked);
    connect(ui.treeWidget, &QTreeWidget::currentItemChanged, this, &MouseConfigDialog::resetMouseCheckBox);
    connect(ui.shortcutEdit, &QLineEdit::textEdited, this, [this](const QString &text) {
        updateBinding(text.isEmpty() ? QMouseSequence{} : QMouseSequence(text));
    });
    for (auto *button : ui.frameMouseOptions->findChildren<QAbstractButton *>())
        connect(button, &QAbstractButton::toggled, this, &MouseConfigDialog::onCheckBox_toggled);
    onCheckBox_toggled();
}

void MouseConfigDialog::onAddSequenceButton_clicked()
{
    Qt::KeyboardModifiers keys;
    if(ui.checkBoxCtrl->isChecked())  keys |= Qt::ControlModifier;
    if(ui.checkBoxAlt->isChecked())   keys |= Qt::AltModifier;
    if(ui.checkBoxShift->isChecked()) keys |= Qt::ShiftModifier;
    if(ui.checkBoxMeta->isChecked()) keys |= Qt::MetaModifier;

    Qt::MouseButtons buttons = Qt::MouseButton::NoButton;
    if(ui.checkBoxLeft->isChecked())     buttons |= Qt::LeftButton;
    if(ui.checkBoxRight->isChecked())    buttons |= Qt::RightButton;
    if(ui.checkBoxWheel->isChecked())    buttons |= Qt::MiddleButton;
    if(ui.checkBoxForward->isChecked())  buttons |= Qt::ForwardButton;
    if(ui.checkBoxBackward->isChecked()) buttons |= Qt::BackButton;
    QMouseValue newval(QKeySequence(keys), buttons,
                       ui.radioButtonUp->isChecked()   ?  Q_MOUSE_DELTA
                     : ui.radioButtonDown->isChecked() ? -Q_MOUSE_DELTA
                     : 0);
    QString seqtext = ui.shortcutEdit->text();
    seqtext += seqtext.isEmpty() ? newval.Key : ", "+newval.Key;
    edit(QMouseSequence(seqtext));
    resetMouseCheckBox();
}

void MouseConfigDialog::onCheckBox_toggled()
{
    bool enabled = ui.checkBoxLeft->isChecked()
            || ui.checkBoxRight->isChecked()
            || ui.checkBoxWheel->isChecked()
            || ui.checkBoxForward->isChecked()
            || ui.checkBoxBackward->isChecked()
            || ui.radioButtonDown->isChecked()
            || ui.radioButtonUp->isChecked();
    ui.addSequenceButton->setEnabled(ui.treeWidget->currentItem() && enabled);
}

void MouseConfigDialog::resetMouseCheckBox()
{
    ui.checkBoxCtrl->setChecked(false);
    ui.checkBoxShift->setChecked(false);
    ui.checkBoxAlt->setChecked(false);
    ui.checkBoxMeta->setChecked(false);

    ui.checkBoxLeft->setChecked(false);
    ui.checkBoxRight->setChecked(false);
    ui.checkBoxWheel->setChecked(false);
    ui.checkBoxForward->setChecked(false);
    ui.checkBoxBackward->setChecked(false);

    ui.radioButtonNone->setChecked(true);
}
