#pragma once

#include <QAction>
#include <QKeySequence>
#include <QPoint>

#include "qactionmanager.h"
#include "qmousesequence.h"

namespace Ui { class MainWindow; }

// Bindings belong to the window whose actions they address.
class ViewerShortcuts
{
public:
    explicit ViewerShortcuts(QString profilePath);
    void bind(Ui::MainWindow &ui);
    void apply(bool scrolling);
    static QPoint scrollDirection(QKeyCombination key);
    void save();

    QAction *actionFor(QKeySequence key);
    QAction *actionFor(QMouseValue event);

    QActionManager<QKeySequence, QKeyCombination, QAction *> keys;
    QActionManager<QMouseSequence, QMouseValue, QAction *> mouse;

private:
    const QString m_profilePath;
};
