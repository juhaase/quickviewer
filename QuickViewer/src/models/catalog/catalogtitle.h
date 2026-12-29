#pragma once

#include <QList>
#include <QString>

// These integer values are part of the catalog schema.
enum class TagKind { Label = 0, Byline = 1, Publisher = 2, Author = 3, Rating = 4 };

struct TagRecord
{
    QString name;
    TagKind kind = TagKind::Label;
    int id = -1;
    int count = 0;
};

struct CatalogTitle
{
    QString name;
    QList<TagRecord> tags;

    static CatalogTitle parse(QStringView fileName);
};
