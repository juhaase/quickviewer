#pragma once

#include <QList>
#include "catalogrecords.h"

// A search changes the visible indices, never the source snapshot.
struct CatalogFilter
{
    QString query;
    bool titlesOnly = false;

    bool operator==(const CatalogFilter &) const = default;
    QList<qsizetype> select(const QList<CatalogVolume> &volumes) const;
};
