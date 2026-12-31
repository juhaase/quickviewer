#pragma once

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QKeySequence>
#include <QLockFile>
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
    void reload();
    void apply(bool scrolling);
    static QPoint scrollDirection(QKeyCombination key);
    bool save();

    // Merge only edits made in this dialog with the latest on-disk profile.
    // Another viewer may have saved independent changes since this one opened.
    template<class Manager>
    bool commit(Manager ViewerShortcuts::*field, Manager &edits)
    {
        // A first launch with a roaming profile may not have a settings directory yet.
        if (!QDir().mkpath(QFileInfo(m_profilePath).absolutePath()))
            return false;
        // QSettings locks the final write. Serialize the preceding conflict
        // check as well when two viewers save at the same time.
        QLockFile lock(m_profilePath + ".shortcuts.lock");
        if (!lock.tryLock(250))
            return false;
        auto &active = this->*field;
        ViewerShortcuts latest(m_profilePath);
        auto &target = latest.*field;
        target.actions() = active.actions();
        target.nameByGroups() = active.nameByGroups();
        const auto &bindings = edits.keyMaps();
        // Release all changed shortcuts before assigning any, including swaps.
        for (auto it = bindings.cbegin(); it != bindings.cend(); ++it) {
            const auto before = active.getKey(it.key());
            if (before == it.value())
                continue;
            const auto saved = target.getKey(it.key());
            if (saved != before && saved != it.value())
                return false;
            target.updateKey(it.key(), {}, true);
        }
        for (auto it = bindings.cbegin(); it != bindings.cend(); ++it) {
            if (active.getKey(it.key()) == it.value())
                continue;
            if (target.markCollisions(it.key(), it.value()))
                return false;
            target.updateKey(it.key(), it.value(), true);
        }
        if (!latest.save())
            return false;
        active = target;
        edits = target;
        return true;
    }

    QAction *actionFor(QKeySequence key);
    QAction *actionFor(QMouseValue event);

    QActionManager<QKeySequence, QKeyCombination, QAction *> keys;
    QActionManager<QMouseSequence, QMouseValue, QAction *> mouse;

private:
    const QString m_profilePath;
};
