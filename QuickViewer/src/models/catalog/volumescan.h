#pragma once

#include <QDateTime>
#include <QFileInfo>
#include <QSize>
#include <QStringList>

struct VolumeOptions;

struct CatalogCover
{
    QString filename;
    QFileInfo info;
    QSize imageSize;
    QSize thumbnailSize;
    QByteArray jpeg;
    QDateTime created;
};

// A scan performs file I/O and decoding only. The caller owns traversal,
// ordering, cancellation, progress and the database transaction.
struct VolumeScan
{
    QString path;
    CatalogCover cover;
    QStringList children;

    static VolumeScan read(const QString &path, const VolumeOptions &options);
};
