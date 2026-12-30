#pragma once

#include <QAbstractListModel>
#include <QCache>
#include <QPixmap>
#include <QSet>

class PageManager;

// Created on first use. Listing order is shared with the volume, pixels
// are independent of the full-resolution viewer and catalog caches.
class PageThumbnails final : public QAbstractListModel
{
public:
    explicit PageThumbnails(PageManager &pages, QObject *parent);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;

    void request(int row);
    void cancelPending() { m_pending.clear(); }

private:
    void resetListing();
    void dispatch();

    PageManager &m_pages;
    QStringList m_names;
    QCache<int, QPixmap> m_images{384};
    QList<int> m_pending;
    QSet<int> m_loading;
    int m_active = 0;
    quint64 m_generation = 0;
};
