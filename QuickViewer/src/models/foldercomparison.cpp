#include "foldercomparison.h"
#include "volumemanager.h"
#include "qzimg.h"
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

FolderComparison::Panels readPair(const ImageDecoder &decoder, const QString &left, const QString &right,
                                  bool showDifference, Scale scale)
{
    const auto read = [&](const QString &path) {
        return path.isEmpty() ? ImageContent{} : decoder.readFile(path, path).page;
    };
    FolderComparison::Panels panels{read(left), read(right)};
    auto &a = panels[0];
    auto &b = panels[1];
    if (a.pixels.isNull() || b.pixels.isNull()) {
        // The view draws a placeholder without allocating another image.
        const auto size = !a.pixels.isNull() ? a.originalSize
                        : !b.pixels.isNull() ? b.originalSize : QSize(256, 256);
        a.originalSize = b.originalSize = size;
    } else if (showDifference && a.originalSize == b.originalSize) {
        auto result = FolderComparison::difference(a.pixels, b.pixels, scale);
        if (!result.isNull()) {
            const auto size = result.size();
            panels.emplaceBack(std::move(result), QString(), size, 0);
        }
    }
    return panels;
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

    // Use one peak for both signs and all channels, preserving color balance.
    int peak = 0;
    if (scale == Scale::Normalized || scale == Scale::Logarithmic) {
        for (int y = 0; y < a.height() && peak < 255; ++y) {
            const auto *l = reinterpret_cast<const QRgb *>(a.constScanLine(y));
            const auto *r = reinterpret_cast<const QRgb *>(b.constScanLine(y));
            for (int x = 0; x < a.width(); ++x) {
                peak = std::max({peak, std::abs(qRed(r[x]) - qRed(l[x])),
                                 std::abs(qGreen(r[x]) - qGreen(l[x])),
                                 std::abs(qBlue(r[x]) - qBlue(l[x]))});
            }
        }
        if (!peak) {
            result.fill(qRgb(128, 128, 128));
            return result;
        }
    }

    // Only 511 possible channel differences. Keep logarithms out of the pixel loop.
    std::array<uchar, 511> table{};
    for (int magnitude = 0; magnitude <= (peak ? peak : 255); ++magnitude) {
        int value = magnitude;
        switch (scale) {
        case Scale::Direct: break;
        case Scale::Half: value = (magnitude + 1) / 2; break;
        case Scale::Normalized: value = qRound(127.0 * magnitude / peak); break;
        case Scale::Logarithmic: value = qRound(127.0 * std::log1p(magnitude) / std::log1p(peak)); break;
        }
        table[255 + magnitude] = uchar(std::min(255, 128 + value));
        table[255 - magnitude] = uchar(std::max(0, 128 - value));
    }
    const auto *tone = table.data() + 255;
    for (int y = 0; y < a.height(); ++y) {
        const auto *l = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        const auto *r = reinterpret_cast<const QRgb *>(b.constScanLine(y));
        auto *out = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < a.width(); ++x)
            out[x] = qRgb(tone[qRed(r[x]) - qRed(l[x])], tone[qGreen(r[x]) - qGreen(l[x])],
                          tone[qBlue(r[x]) - qBlue(l[x])]);
    }
    return result;
}

FolderComparison::FolderComparison(Listing listing, ImageDecoder decoder)
    : m_listing(std::move(listing)), m_decoder(std::move(decoder))
{
    // Do the subtraction before any decoder or viewport downsampling.
    m_decoder.options.dontShrink = true;
    m_decoder.firstFrameOnly = true;
    connect(&m_current, &QFutureWatcherBase::finished, this, [this] {
        const auto panels = m_current.result();
        const int index = m_requested;
        qsizetype bytes = 0;
        for (const auto &panel : panels)
            bytes += panel.pixels.sizeInBytes();
        if (bytes <= 128 * 1024 * 1024) {
            if (index + 1 < size())
                request(index + 1, 0);
            if (index > 0)
                request(index - 1, 0);
        }
        emit ready(index, panels);
    });
}

void FolderComparison::select(int index)
{
    if (index == m_requested || index < 0 || index >= size())
        return;
    m_requested = index;
    // Replacing the watched future also drops queued results for older turns.
    m_current.setFuture(request(index, ImageDecoder::displayPriority));
}

QFuture<FolderComparison::Panels> FolderComparison::request(int index, int priority)
{
    const auto key = QString::number(index);
    if (m_pairs.retain(key))
        return m_pairs.value(key);
    const auto path = [index](const QString &root, const QStringList &names) {
        return index < names.size() ? QDir(root).filePath(names.at(index)) : QString();
    };
    auto job = QtConcurrent::task([decoder = m_decoder, scale = options().scale,
                                   show = options().difference,
                                   left = path(options().left, m_listing.left),
                                   right = path(options().right, m_listing.right)] {
        return readPair(decoder, left, right, show, scale);
    }).withPriority(priority).spawn();
    m_pairs.insert(key, job);
    return job;
}
