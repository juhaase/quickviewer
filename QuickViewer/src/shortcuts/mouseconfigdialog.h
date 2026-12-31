#pragma once

#include "qmousesequence.h"
#include "shortcutdialog.h"

class MouseConfigDialog final : public ShortcutDialog<QMouseSequence, QMouseValue>
{
    Q_OBJECT
public:
    MouseConfigDialog(Manager &active, QWidget *parent, Commit commit);

private:
    void resetMouseCheckBox();
    void onAddSequenceButton_clicked();
    void onCheckBox_toggled();
};
