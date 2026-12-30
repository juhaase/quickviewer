#pragma once

#include "futurecache.h"
#include "imagedecoder.h"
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

    FolderComparison(Listing listing, ImageDecoder decoder);
    int size() const { return m_listing.size(); }
    int requested() const { return m_requested; }
    const ViewerProfile::Comparison &options() const { return m_listing.options; }
    void select(int index);

signals:
    void ready(int index, const Panels &panels);

private:
    QFuture<Panels> request(int index, int priority);
    const Listing m_listing;
    ImageDecoder m_decoder;
    int m_requested = -1;
    FutureCache<Panels> m_pairs{3, false};
    QFutureWatcher<Panels> m_current;
};
