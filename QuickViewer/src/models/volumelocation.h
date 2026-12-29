#pragma once

#include <QDir>
#include <QString>

// Bookmarks use ordinary image paths or a volume and an internal name.
// Only the first separator belongs to the viewer. Keep member names intact.
struct VolumeLocation
{
    QString root;
    QString member;
    bool imageFile = false;

    static VolumeLocation parse(const QString &path);

    QString path() const {
        return member.isEmpty() ? root : QDir::fromNativeSeparators(root) + "::" + member;
    }
};
