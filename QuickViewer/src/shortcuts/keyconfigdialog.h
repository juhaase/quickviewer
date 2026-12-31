#pragma once

#include "shortcutdialog.h"

class KeyConfigDialog final : public ShortcutDialog<QKeySequence, QKeyCombination>
{
    Q_OBJECT
public:
    KeyConfigDialog(Manager &active, QWidget *parent, Commit commit);
};
