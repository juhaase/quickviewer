#include "catalogfilter.h"

#include <QStringList>
#include <algorithm>

QList<qsizetype> CatalogFilter::select(const QList<CatalogVolume> &volumes) const
{
    QStringList required, excluded;
    const auto words = query.toLower().split(' ', Qt::SkipEmptyParts);
    for (const auto &word : words) {
        if (word.startsWith('-'))
            excluded.append(word.mid(1));
        else
            required.append(word);
    }

    QList<qsizetype> rows;
    for (qsizetype i = 0; i < volumes.size(); ++i) {
        const auto &volume = volumes.at(i);
        if (volume.thumbnail.isEmpty())
            continue;
        const auto &title = titlesOnly ? volume.foldedTitle : volume.foldedFileName;
        const auto contains = [&](const QString &word) { return title.contains(word); };
        if (std::ranges::all_of(required, contains) && std::ranges::none_of(excluded, contains))
            rows.append(i);
    }
    return rows;
}
