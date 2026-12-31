#pragma once

#include <QFileSystemWatcher>
#include <QSet>

// Use the watcher's actual paths. Renaming or replacing a file can
// silently remove its watch, even if the wanted filenames haven't changed.
inline bool syncWatches(QFileSystemWatcher &watcher, const QStringList &old, const QStringList &wanted)
{
    if (old == wanted)
        return true;
    const QSet<QString> current(old.begin(), old.end());
    const QSet<QString> target(wanted.begin(), wanted.end());
    // On Windows files in one directory can share a notification handle.
    // Add the next page before releasing the previous one.
    const auto added = target - current;
    const bool success = added.isEmpty() || watcher.addPaths(added.values()).isEmpty();
    const auto removed = current - target;
    if (!removed.isEmpty())
        watcher.removePaths(removed.values());
    return success;
}
