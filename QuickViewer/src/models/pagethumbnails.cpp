#include "pagethumbnails.h"
#include "fileloaderarchive.h"
#include "imageformats.h"
#include "pagemanager.h"
#include <QImageReader>
#include <QtConcurrent>

namespace {
QImage readThumbnail(QIODevice &device, const QString &name)
{
    constexpr QSize limit(256, 256);
    auto hint = ImageFormats::pageHint(name);
    for (;;) {
        QImageReader reader(&device, hint);
        if (!reader.canRead()) {
            if (hint.isEmpty() || !device.seek(0))
                return {};
            hint.clear();
            continue;
        }
        reader.setAutoTransform(true);
        const auto size = reader.size();
        if (!size.isEmpty() && size.boundedTo(limit) != size)
            reader.setScaledSize(size.scaled(limit, Qt::KeepAspectRatio).expandedTo({1, 1}));
        auto image = reader.read(); // Only the first frame of an animation.
        if (image.width() > limit.width() || image.height() > limit.height())
            image = image.scaled(image.size().scaled(limit, Qt::KeepAspectRatio).expandedTo({1, 1}),
                                 Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        return image;
    }
}

QFuture<QImage> loadThumbnail(const VolumeManager &volume, const QString &name)
{
    // A canceled request can still be decoding after its volume is evicted.
    // The worker never borrows a viewer, file loader or model.
    if (const auto *archive = dynamic_cast<const FileLoaderArchive *>(volume.FileLoader())) {
        return QtConcurrent::task([read = archive->detachedRead(name), name] {
            auto bytes = read();
            QBuffer buffer(&bytes);
            return buffer.open(QIODevice::ReadOnly) ? readThumbnail(buffer, name) : QImage();
        }).withPriority(-2).spawn();
    }
    return QtConcurrent::task([path = volume.getPathByFileName(name), name] {
        QFile file(path);
        return FileLoaderDirectory::openImage(file) ? readThumbnail(file, name) : QImage();
    }).withPriority(-2).spawn();
}
}

PageThumbnails::PageThumbnails(PageManager &pages, QObject *parent)
    : QAbstractListModel(parent), m_pages(pages)
{
    connect(&pages, &PageManager::listingChanged, this, &PageThumbnails::resetListing);
    connect(&pages, &PageManager::volumeChanged, this, &PageThumbnails::resetListing);
    resetListing();
}

void PageThumbnails::resetListing()
{
    beginResetModel();
    ++m_generation;
    m_pending.clear();
    m_loading.clear();
    m_images.clear();
    const auto *volume = m_pages.currentVolume();
    m_names = volume ? volume->orderedNames() : QStringList();
    endResetModel();
}

int PageThumbnails::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_names.size());
}

QVariant PageThumbnails::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_names.size())
        return {};
    const auto &name = m_names.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return QFileInfo(name).fileName();
    case Qt::ToolTipRole:
        return name;
    case Qt::DecorationRole:
        if (auto *image = m_images.object(index.row()))
            return *image;
    }
    return {};
}

void PageThumbnails::request(int row)
{
    if (row < 0 || row >= rowCount() || m_images.contains(row)
        || m_loading.contains(row) || m_pending.contains(row))
        return;
    m_pending.append(row);
    dispatch();
}

void PageThumbnails::dispatch()
{
    const auto *volume = m_pages.currentVolume();
    const int limit = m_pages.isArchive() ? 1 : 2;
    while (volume && m_active < limit && !m_pending.isEmpty()) {
        const int row = m_pending.takeFirst();
        ++m_active;
        m_loading.insert(row);
        auto *job = new QFutureWatcher<QImage>(this);
        connect(job, &QFutureWatcher<QImage>::finished, this, [this, job, row, generation = m_generation] {
            --m_active;
            if (generation == m_generation) {
                m_loading.remove(row);
                // A failed read is cached too, so painting never starts a retry loop.
                m_images.insert(row, new QPixmap(QPixmap::fromImage(job->result())));
                emit dataChanged(index(row), index(row), {Qt::DecorationRole});
            }
            job->deleteLater();
            dispatch();
        });
        job->setFuture(loadThumbnail(*volume, m_names.at(row)));
    }
}
