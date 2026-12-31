#include "foldercomparison.h"
#include "volumemanager.h"
#include "qzimg.h"
#include "parallelrows.h"
#include "pixelrows.h"
#include "prefetch.h"
#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrent>
#include <algorithm>
#include <array>
#include <cmath>

using Scale = qvEnums::DifferenceScale;

std::optional<FolderComparison::Listing> FolderComparison::scan(ViewerProfile::Comparison options)
{
    for (const auto *path : {&options.left, &options.right}) {
        const QFileInfo folder(*path);
        if (!folder.isAbsolute() || !folder.isDir() || !folder.isReadable())
            return {};
    }
    const auto files = [](const QString &root) {
        return VolumeManager::scanFolder(root, false, qvEnums::SortByFileName).images;
    };
    return Listing{options, files(options.left), files(options.right)};
}

namespace {
// Compare visible RGB over a fixed neutral background. A fully transparent
// pixel's hidden RGB must never dominate the shared normalization range.
QImage onGray(const QImage &source)
{
    if (!source.hasAlphaChannel())
        return QZimg::toPackedImage(source);
    QImage rgb(source.size(), QImage::Format_RGB32);
    if (!rgb.isNull()) {
        rgb.fill(qRgb(128, 128, 128));
        QPainter painter(&rgb);
        painter.drawImage(rgb.rect(), source);
    }
    return rgb;
}
}

QImage FolderComparison::difference(const QImage &left, const QImage &right, Scale scale)
{
    if (left.isNull() || left.size() != right.size())
        return {};
    const auto a = onGray(left);
    const auto b = onGray(right);
    QImage result(left.size(), QImage::Format_RGB32);
    if (a.isNull() || b.isNull() || result.isNull())
        return {};

    const auto &rows = QZimg::pixelRows();
    const unsigned width = a.width(), height = a.height();
    const unsigned workers = QZimg::workerCount(qint64(width) * height);
    const auto line = [](const QImage &image, unsigned y) {
        return reinterpret_cast<const uint32_t *>(image.constScanLine(y));
    };

    // Normalization needs one peak across both signs and all channels.
    // Direct and half scale are single-pass operations.
    std::array<int, 511> table;
    int *tone = nullptr;
    if (scale == Scale::Normalized || scale == Scale::Logarithmic) {
        std::atomic_int peak{0};
        QZimg::parallelRows(height, 16, workers, [&](unsigned, unsigned begin, unsigned end) {
            int best = peak.load(std::memory_order_relaxed);
            for (unsigned y = begin; y < end && best < 255; ++y)
                best = std::max(best, rows.peakDifference(line(a, y), line(b, y), width));
            int seen = peak.load(std::memory_order_relaxed);
            while (seen < best && !peak.compare_exchange_weak(seen, best, std::memory_order_relaxed)) {}
        });
        const int maximum = peak.load(std::memory_order_relaxed);
        if (!maximum) {
            result.fill(qRgb(128, 128, 128));
            return result;
        }
        // Only 511 possible channel differences. Keep logarithms out of the pixel loop.
        tone = table.data() + 255;
        for (int d = 0; d <= maximum; ++d) {
            const int value = scale == Scale::Normalized ? qRound(127.0 * d / maximum)
                : qRound(127.0 * std::log1p(d) / std::log1p(maximum));
            tone[d] = 128 + value;
            tone[-d] = 128 - value;
        }
    }

    auto *dest = result.bits();
    const auto stride = result.bytesPerLine();
    QZimg::parallelRows(height, 16, workers, [&](unsigned, unsigned begin, unsigned end) {
        for (unsigned y = begin; y < end; ++y)
            rows.difference(reinterpret_cast<uint32_t *>(dest + y * stride), line(a, y), line(b, y),
                            width, tone, scale == Scale::Half);
    });
    return result;
}

// Only the GUI thread mutates a pair. Workers own their inputs and share
// just the two header hints. Eviction cancels queued jobs and disconnects
// their results even when a decoder has already started.
struct FolderComparison::Pair
{
    explicit Pair(int index) : index(index) {}
    ~Pair() {
        for (auto &job : jobs)
            if (job.isRunning())
                job.cancel();
    }

    qint64 bytes() const {
        qint64 total = 0;
        for (const auto &panel : panels)
            total += panel.pixels.sizeInBytes();
        return total;
    }

    const int index;
    Panels panels = Panels(2);
    int pending = 0;
    std::array<QFuture<ImageContent>, 3> jobs;
    using Headers = std::array<std::atomic<QSize>, 2>;
    std::shared_ptr<Headers> headers = std::make_shared<Headers>();
};

FolderComparison::FolderComparison(Listing listing, ImageDecoder decoder, int capacity)
    : m_listing(std::move(listing)), m_decoder(std::move(decoder)), m_capacity(std::max(1, capacity))
{
    // Do the subtraction before any decoder or viewport downsampling.
    m_decoder.options.dontShrink = true;
    m_decoder.firstFrameOnly = true;
}

#ifdef QV_VERIFY
bool FolderComparison::cached(int index) const
{
    const auto pair = m_pairs.value(index);
    return pair && !pair->pending;
}
#endif

void FolderComparison::select(int index)
{
    if (index == m_requested || index < 0 || index >= size())
        return;
    const bool backwards = index < m_requested;
    m_requested = index;
    m_window.clear();
    const int anchor = backwards ? size() - 1 - index : index;
    for (int step : prefetchOffsets(Prefetch::Normal, m_capacity, anchor, size()))
        m_window.append(backwards ? index - step : index + step);

    // Keep at most one speculative pair in flight. Drop outdated work on a
    // jump, but promote an in-progress neighbor without decoding it twice.
    bool busy = false;
    for (int i : std::as_const(m_window)) {
        const auto pair = m_pairs.value(i);
        if (pair && pair->pending && i != index && std::exchange(busy, true))
            m_pairs.remove(i);
    }
    m_pairs.removeIf([this](auto it) { return !m_window.contains(it.key()); });

    if (const auto pair = m_pairs.value(index))
        publish(pair);
    else
        request(index);
}

void FolderComparison::request(int index)
{
    auto pair = std::make_shared<Pair>(index);
    m_pairs.insert(index, pair);
    const int priority = index == m_requested ? ImageDecoder::displayPriority : 0;
    const auto read = [&](int side, const QString &root, const QStringList &names) {
        if (index >= names.size())
            return;
        const QString path = QDir(root).filePath(names.at(index));
        pair->panels[side].path = path;
        watch(pair, side, QtConcurrent::task([decoder = m_decoder, path, headers = pair->headers, side] {
            return decoder.readFile(path, path, &(*headers)[side]).page;
        }).withPriority(priority).spawn());
    };
    read(0, options().left, m_listing.left);
    read(1, options().right, m_listing.right);
}

void FolderComparison::watch(const std::shared_ptr<Pair> &pair, int side, QFuture<ImageContent> job)
{
    ++pair->pending;
    pair->jobs[side] = job;
    auto *watcher = new QFutureWatcher<ImageContent>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, weak = std::weak_ptr(pair), side, watcher] {
        watcher->deleteLater();
        const auto current = weak.lock();
        if (!current || watcher->isCanceled())
            return;
        auto &panels = current->panels;
        panels[side] = watcher->future().takeResult();
        --current->pending;
        if (side == 2) {
            if (panels[2].pixels.isNull())
                panels.removeLast();
        } else if (!current->pending && options().difference) {
            const auto &a = panels.at(0), &b = panels.at(1);
            if (!a.pixels.isNull() && !b.pixels.isNull() && a.originalSize == b.originalSize
                    && a.pixels.size() == b.pixels.size()) {
                const int priority = current->index == m_requested ? ImageDecoder::displayPriority : 0;
                auto diff = QtConcurrent::task([left = a.pixels, right = b.pixels, scale = options().scale] {
                    auto pixels = difference(left, right, scale);
                    return ImageContent(std::move(pixels), {}, left.size(), 0);
                }).withPriority(priority).spawn();
                panels.emplaceBack();
                watch(current, 2, std::move(diff));
            }
        }
        publish(current);
    });
    watcher->setFuture(job);
}

void FolderComparison::publish(const std::shared_ptr<Pair> &current)
{
    const auto &pair = *current;
    if (!pair.pending)
        QTimer::singleShot(0, this, &FolderComparison::fillCache);
    if (pair.index != m_requested)
        return;

    Panels snapshot = pair.panels;
    const bool left = !snapshot.at(0).pixels.isNull(), right = !snapshot.at(1).pixels.isNull();
    if (!left || !right) {
        if (pair.pending && !left && !right)
            return; // No usable pixels yet. Keep the previous pair on screen.
        const int missing = left ? 1 : 0;
        const QSize known = left || right ? snapshot.at(1 - missing).originalSize : QSize(256, 256);
        const QSize hint = pair.pending ? (*pair.headers)[missing].load(std::memory_order_relaxed) : QSize();
        snapshot[missing].originalSize = hint.isEmpty() ? known : hint;
        if (!left && !right)
            snapshot[1].originalSize = known;
        if (pair.pending && options().difference && snapshot.at(missing).originalSize == known)
            snapshot.emplaceBack();
    }
    if (snapshot.size() == 3 && snapshot.at(2).pixels.isNull())
        snapshot[2].originalSize = snapshot.at(0).originalSize;
    // A rapid jump away and back can recreate the same index with new pixels.
    // Only refine the scene if it belongs to this exact decode.
    const bool refinement = m_visible.lock() == current;
    m_visible = current;
    m_pending = pair.pending != 0;
    emit ready(pair.index, snapshot, refinement);
}

void FolderComparison::fillCache()
{
    const auto selected = m_pairs.value(m_requested);
    if (!selected || selected->pending)
        return;

    // Include both originals and the difference in the budget. Always keep
    // the selected pair. Recheck actual sizes after each speculative decode.
    constexpr qint64 budget = (sizeof(void *) == 8 ? 2048LL : 256LL) * 1024 * 1024;
    qint64 remaining = budget - selected->bytes();
    int next = -1;
    bool busy = false;
    for (int i = 1; i < m_window.size(); ++i) {
        const int index = m_window.at(i);
        const auto pair = m_pairs.value(index);
        remaining -= pair && !pair->pending ? pair->bytes() : selected->bytes();
        if (remaining < 0) {
            while (m_window.size() > i)
                m_pairs.remove(m_window.takeLast());
            break;
        }
        if (!pair && next < 0)
            next = index;
        if (pair && pair->pending)
            busy = true;
    }
    if (!busy && next >= 0)
        request(next);
}
