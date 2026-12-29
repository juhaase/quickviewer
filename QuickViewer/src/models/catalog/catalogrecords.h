#pragma once

#include <QDateTime>
#include <QMetaType>

struct CatalogRecord
{
    int id = 0;
    int baseVolumeId = 0;
    QString name;
    QString path;
    QDateTime createdAt;
    QDateTime updatedAt;
    bool created = false;
};
Q_DECLARE_METATYPE(CatalogRecord)

// The model may keep an older list while a new catalog is being built.
// Only encoded cover bytes cross this boundary. Icons belong to the view.
struct CatalogVolume
{
    int id = 0;
    int parentId = 0;
    int thumbnailId = 0;
    int catalogId = 0;
    QString title;
    QString fileName;
    QString foldedTitle;
    QString foldedFileName;
    QString path;
    QByteArray thumbnail;
};
