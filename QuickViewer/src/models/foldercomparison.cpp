#include "foldercomparison.h"
#include "filewatches.h"
#include "volumemanager.h"
#include "qzimg.h"
#include "parallelrows.h"
#include "pixelrows.h"
#include "prefetch.h"
#include <QGuiApplication>
#include <QtConcurrent>
#include <algorithm>
#include <array>
#include <cmath>

using Scale = qvEnums::DifferenceScale;

static FolderComparison::Listing scanInputs(const ViewerProfile::Comparison &options)
{
    const auto files = [](const QString &root) {
        return VolumeManager::scanFolder(root, false, qvEnums::SortByFileName);
    };
    return {options, files(options.left), files(options.right)};
}

std::optional<FolderComparison::Listing> FolderComparison::scan(ViewerProfile::Comparison options)
{
    for (const auto *path : {&options.left, &options.right}) {
        const QFileInfo folder(*path);
        if (!folder.isAbsolute() || !folder.isDir() || !folder.isReadable())
            return {};
    }
    return scanInputs(options);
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

    bool needsDifference() const {
        const auto &a = panels.at(0), &b = panels.at(1);
        return !pending && panels.size() == 2 && !a.pixels.isNull() && !b.pixels.isNull()
                && a.originalSize == b.originalSize && a.pixels.size() == b.pixels.size();
    }

    const int index;
    Panels panels = Panels(2);
    int pending = 0;
    bool refreshing = false;
    std::array<int, 2> retries{};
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
    m_watchTimer.setSingleShot(true);
    m_refreshTimer.setSingleShot(true);
    connect(&m_watchTimer, &QTimer::timeout, this, &FolderComparison::watchInputs);
    connect(&m_refreshTimer, &QTimer::timeout, this, &FolderComparison::refresh);
    connect(&m_files, &QFileSystemWatcher::directoryChanged, this, [this] { scheduleRefresh(); });
    connect(&m_files, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
        // A same-size edit can have the same timestamp as the previous image.
        m_modified.insert(path);
        scheduleRefresh();
    });
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive)
            scheduleRefresh();
    });
    // Close the gap between the dialog's scan and installing the watches.
    scheduleRefresh();
}

#ifdef QV_VERIFY
std::optional<FolderComparison::Panels> FolderComparison::cached(int index) const
{
    const auto pair = m_pairs.value(index);
    if (!pair || pair->pending)
        return {};
    return pair->panels;
}
#endif

void FolderComparison::select(int index)
{
    if (index == m_requested || index < 0 || index >= size())
        return;
    const bool backwards = index < m_requested;
    m_requested = index;
    updateWindow(backwards);
    if (const auto pair = m_pairs.value(index))
        publish(pair);
    else
        request(index);
}

void FolderComparison::setDifferenceVisible(bool show)
{
    if (show == options().difference)
        return;
    m_listing.options.difference = show;
    if (const auto pair = m_pairs.value(m_requested))
        publish(pair);
}

void FolderComparison::updateWindow(bool backwards)
{
    const int index = m_requested;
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

    m_watchTimer.start(0);
}

void FolderComparison::request(int index, Panels retained)
{
    auto pair = std::make_shared<Pair>(index);
    if (!retained.empty()) {
        pair->refreshing = true;
        pair->panels = std::move(retained);
    }
    m_pairs.insert(index, pair);
    const auto read = [&](int side, const QString &root, const QStringList &names) {
        if (index >= names.size() || !pair->panels.at(side).pixels.isNull())
            return;
        pair->panels[side].path = QDir(root).filePath(names.at(index));
        ++pair->pending;
        readSide(pair, side);
    };
    read(0, options().left, m_listing.left.images);
    read(1, options().right, m_listing.right.images);
    m_watchTimer.start(0);
    if (!pair->pending)
        publish(pair); // A side disappeared and the remaining image is already decoded.
}

void FolderComparison::readSide(const std::shared_ptr<Pair> &pair, int side)
{
    const int priority = pair->index == m_requested ? ImageDecoder::displayPriority : 0;
    const auto &path = pair->panels.at(side).path;
    watch(pair, side, QtConcurrent::task([decoder = m_decoder, path, headers = pair->headers, side] {
        return decoder.readFile(path, path, &(*headers)[side]).page;
    }).withPriority(priority).spawn());
}

void FolderComparison::startDifference(const std::shared_ptr<Pair> &pair)
{
    const int priority = pair->index == m_requested ? ImageDecoder::displayPriority : 0;
    auto diff = QtConcurrent::task([left = pair->panels.at(0).pixels, right = pair->panels.at(1).pixels,
                                    scale = options().scale] {
        auto pixels = difference(left, right, scale);
        return ImageContent(std::move(pixels), {}, left.size(), 0);
    }).withPriority(priority).spawn();
    pair->panels.emplaceBack();
    ++pair->pending;
    watch(pair, 2, std::move(diff));
}

void FolderComparison::watch(const std::shared_ptr<Pair> &pair, int side, QFuture<ImageContent> job)
{
    pair->jobs[side] = job;
    auto *watcher = new QFutureWatcher<ImageContent>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, weak = std::weak_ptr(pair), side, watcher] {
        watcher->deleteLater();
        const auto current = weak.lock();
        if (!current || m_pairs.value(current->index) != current || watcher->isCanceled())
            return;
        auto &panels = current->panels;
        panels[side] = watcher->future().takeResult();
        // A writer may have truncated or locked the file. Keep this side
        // pending briefly without tying up a worker, then show a real error
        // if it still cannot be decoded. Evicting the pair cancels retries.
        if (side < 2 && current->refreshing && panels.at(side).pixels.isNull() && current->retries[side] < 3) {
            QTimer::singleShot(150 << current->retries[side]++, this, [this, weak, side] {
                if (const auto retry = weak.lock())
                    readSide(retry, side);
            });
            return;
        }
        --current->pending;
        if (side == 2 && !options().difference) {
            // The user hid this panel during calculation. Keep the result
            // for a quick toggle back without repainting the original pair.
            fillCache();
            return;
        }
        publish(current);
    });
    watcher->setFuture(job);
}

void FolderComparison::publish(const std::shared_ptr<Pair> &current)
{
    const bool show = options().difference;
    if (show && current->needsDifference())
        startDifference(current);
    if (!current->pending)
        QTimer::singleShot(0, this, &FolderComparison::fillCache);
    // A hidden difference may finish and stay cached. It must neither
    // delay the two originals nor add a third panel after the user hid it.
    const bool pending = current->pending && (show || current->panels.size() == 2);
    if (!pending)
        current->refreshing = false;
    const auto &pair = *current;
    // Keep an already displayed row together during a save. Never combine
    // replacement pixels with the previous difference or flash blank panels.
    if (pair.index != m_requested || (pair.refreshing && pending))
        return;

    Panels snapshot = pair.panels;
    if (snapshot.size() == 3 && (!show || (!pending && snapshot.at(2).pixels.isNull())))
        snapshot.removeLast();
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
        if (pair.pending && show && snapshot.at(missing).originalSize == known)
            snapshot.emplaceBack();
    }
    if (snapshot.size() == 3 && snapshot.at(2).pixels.isNull())
        snapshot[2].originalSize = snapshot.at(0).originalSize;
    // A rapid jump away and back can recreate the same index with new pixels.
    // Only refine the scene if it belongs to this exact decode.
    const bool refinement = m_visible.lock() == current;
    m_visible = current;
    m_pending = pending;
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
            m_watchTimer.start(0);
            break;
        }
        if (next < 0 && (!pair || (options().difference && pair->needsDifference())))
            next = index;
        if (pair && pair->pending)
            busy = true;
    }
    if (!busy && next >= 0) {
        if (const auto cached = m_pairs.value(next))
            startDifference(cached);
        else
            request(next);
    }
}

void FolderComparison::watchInputs()
{
    // Register the rolling cache, including in-flight reads. Coalesce updates
    // during rapid navigation and keep filesystem work out of select().
    QStringList paths;
    for (const auto &pair : std::as_const(m_pairs)) {
        for (const auto &panel : std::as_const(pair->panels))
            if (!panel.path.isEmpty())
                paths.append(panel.path);
    }
    const bool roots = syncWatches(m_files, m_files.directories(), {options().left, options().right});
    const bool files = syncWatches(m_files, m_files.files(), paths);
    if (!roots || !files)
        scheduleRefresh(2000); // A folder may be temporarily missing or unwatchable.
}

void FolderComparison::scheduleRefresh(int delay)
{
    if (!m_refreshTimer.isActive() || m_refreshTimer.remainingTime() > delay)
        m_refreshTimer.start(delay);
}

void FolderComparison::refresh()
{
    if (m_scan) {
        scheduleRefresh();
        return;
    }
    m_scan = new QFutureWatcher<Listing>(this);
    // Edits arriving during a scan belong to the next pass. Workers never
    // retain the comparison or the active selection.
    connect(m_scan, &QFutureWatcherBase::finished, this, [this, modified = std::exchange(m_modified, {})] {
        auto *scan = std::exchange(m_scan, nullptr);
        scan->deleteLater();
        applyListing(scan->future().takeResult(), modified);
    });
    m_scan->setFuture(QtConcurrent::run(scanInputs, options()));
}

void FolderComparison::applyListing(Listing listing, const QSet<QString> &modified)
{
    const int oldSize = size();
    const int next = listing.size() ? std::clamp(m_requested, 0, listing.size() - 1) : -1;
    Panels retained;
    // Compare each cached position, not just filenames. Inserting a file
    // on one side also changes the partners of all subsequent images.
    for (auto it = m_pairs.begin(); it != m_pairs.end();) {
        const int index = it.key();
        const auto &pair = it.value();
        const auto changed = [&](int side, const auto &before, const auto &after) {
            const auto name = after.images.value(index);
            return before.images.value(index) != name || (!name.isEmpty()
                && (modified.contains(pair->panels.at(side).path)
                    || before.versions.value(name) != after.versions.value(name)));
        };
        const bool left = changed(0, m_listing.left, listing.left);
        const bool right = changed(1, m_listing.right, listing.right);
        if (!left && !right) {
            ++it;
            continue;
        }
        if (index == next && (pair == m_visible.lock() || pair->refreshing)) {
            retained.resize(2);
            if (!left)
                retained[0] = pair->panels.at(0);
            if (!right)
                retained[1] = pair->panels.at(1);
        }
        it = m_pairs.erase(it);
    }
    // Only the file lists belong to the scan. A user can change the
    // difference setting while the worker is reading those directories.
    m_listing.left = std::move(listing.left);
    m_listing.right = std::move(listing.right);
    m_watchTimer.start(0); // Rearm watches dropped by atomic file replacement.
    if (next < 0) {
        m_requested = -1;
        m_window.clear();
        m_visible.reset();
        m_pending = false;
        if (oldSize)
            emit ready(0, {}, false);
        return;
    }
    if (next != m_requested) {
        select(next);
        return;
    }
    if (oldSize != size())
        updateWindow(false);
    if (const auto pair = m_pairs.value(next)) {
        if (oldSize != size())
            publish(pair); // Refresh the count without resetting zoom or pan.
        else
            fillCache();
    } else {
        request(next, std::move(retained));
    }
}
