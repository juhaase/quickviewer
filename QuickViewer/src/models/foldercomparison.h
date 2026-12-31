#pragma once

#include "imagedecoder.h"
#include <QHash>
#include <QObject>
#include <memory>
#include <optional>

// A comparison owns one immutable, naturally sorted listing for each side.
// A single navigation position refers to one pair, even with a third panel.
class FolderComparison final : public QObject
{
    Q_OBJECT
public:
    using Panels = QVector<ImageContent>;
    struct Listing {
        ViewerProfile::Comparison options;
        QStringList left;
        QStringList right;
        int size() const { return int(qMax(left.size(), right.size())); }
    };

    static std::optional<Listing> scan(ViewerProfile::Comparison options);
    static QImage difference(const QImage &left, const QImage &right, qvEnums::DifferenceScale scale);

    FolderComparison(Listing listing, ImageDecoder decoder, int capacity);
    int size() const { return m_listing.size(); }
    int requested() const { return m_requested; }
    bool pending() const { return m_pending; }
    const ViewerProfile::Comparison &options() const { return m_listing.options; }
    void select(int index);
#ifdef QV_VERIFY
    bool cached(int index) const;
#endif

signals:
    void ready(int index, const Panels &panels, bool refinement);

private:
    struct Pair;
    void request(int index);
    void watch(const std::shared_ptr<Pair> &pair, int side, QFuture<ImageContent> job);
    void publish(const std::shared_ptr<Pair> &current);
    void fillCache();

    const Listing m_listing;
    ImageDecoder m_decoder;
    const int m_capacity;
    int m_requested = -1;
    std::weak_ptr<Pair> m_visible;
    bool m_pending = false;
    QList<int> m_window;
    QHash<int, std::shared_ptr<Pair>> m_pairs;
};
