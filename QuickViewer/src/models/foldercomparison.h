#pragma once

#include "fileloaderdirectory.h"
#include "imagedecoder.h"
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <memory>
#include <optional>

// Each comparison owns a naturally sorted snapshot for each side.
// A single navigation position refers to one pair, even with a third panel.
class FolderComparison final : public QObject
{
    Q_OBJECT
public:
    using Panels = QVector<ImageContent>;
    struct Listing {
        ViewerProfile::Comparison options;
        FileLoaderDirectory::Listing left, right;
        int size() const { return int(qMax(left.images.size(), right.images.size())); }
    };

    static std::optional<Listing> scan(ViewerProfile::Comparison options);
    static QImage difference(const QImage &left, const QImage &right, qvEnums::DifferenceScale scale);

    FolderComparison(Listing listing, ImageDecoder decoder, int capacity);
    int size() const { return m_listing.size(); }
    int requested() const { return m_requested; }
    bool pending() const { return m_pending; }
    const ViewerProfile::Comparison &options() const { return m_listing.options; }
    void select(int index);
    void setDifferenceVisible(bool show);
#ifdef QV_VERIFY
    std::optional<Panels> cached(int index) const;
#endif

signals:
    void ready(int index, const Panels &panels, bool refinement);

private:
    struct Pair;
    void updateWindow(bool backwards);
    void request(int index, Panels retained = {});
    void readSide(const std::shared_ptr<Pair> &pair, int side);
    void startDifference(const std::shared_ptr<Pair> &pair);
    void watch(const std::shared_ptr<Pair> &pair, int side, QFuture<ImageContent> job);
    void publish(const std::shared_ptr<Pair> &current);
    void fillCache();
    void watchInputs();
    void scheduleRefresh(int delay = 100);
    void refresh();
    void applyListing(Listing listing, const QSet<QString> &modified);

    Listing m_listing;
    ImageDecoder m_decoder;
    const int m_capacity;
    int m_requested = -1;
    std::weak_ptr<Pair> m_visible;
    bool m_pending = false;
    QList<int> m_window;
    QHash<int, std::shared_ptr<Pair>> m_pairs;
    QFileSystemWatcher m_files;
    QTimer m_watchTimer, m_refreshTimer;
    QSet<QString> m_modified;
    QFutureWatcher<Listing> *m_scan = nullptr;
};
