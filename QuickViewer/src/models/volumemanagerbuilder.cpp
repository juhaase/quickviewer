#include "volumemanagerbuilder.h"
#include "viewertrace.h"
#include "fileloadersubdirectory.h"
#include "fileloaderarchive.h"

std::unique_ptr<VolumeManager> VolumeManagerBuilder::create(const QString &path, bool thumbnail) const
{
    if (path.isEmpty())
        return {};
    std::unique_ptr<IFileLoader> loader;
    if (QDir(path).exists()) {
        if (m_options.recursive)
            loader = std::make_unique<FileLoaderSubDirectory>(nullptr, path);
        else
            loader = std::make_unique<FileLoaderDirectory>(nullptr, path);
    } else if (IFileLoader::isArchiveFile(path)) {
        loader = std::make_unique<FileLoaderArchive>(nullptr, path, !thumbnail && m_options.extractSolid);
    } else {
        return {};
    }
    return std::make_unique<VolumeManager>(std::move(loader), m_options);
}

std::unique_ptr<VolumeManager> VolumeManagerBuilder::build(bool onlyCover) const
{
    auto volume = create(m_path);
    if (!volume)
        return {};
    volume->enumerate();
    if (!volume->size() && (onlyCover || volume->isArchive()))
        return {};
    if (onlyCover)
        volume->prefetch(0, Prefetch::Cover, {});
    return volume;
}

VolumeManager *VolumeManagerBuilder::buildAsync(bool onlyCover) const
{
    auto volume = build(onlyCover);
    if (volume)
        volume->moveToThread(m_owner);
    return volume.release();
}

std::unique_ptr<VolumeManager> VolumeManagerBuilder::buildForAssoc(
        const QString &member, QSize viewport, const DirectoryImage &source, std::stop_token stop) const
{
    QV_TRACE(OpenListing);
    if (stop.stop_requested())
        return {};
    auto volume = build(false);
    if (stop.stop_requested() || !volume || volume->isArchive())
        return {};
    volume->setRandomOrder(m_options.shuffleFolder, member);
    const auto index = volume->indexOf(member);
    if (index < 0)
        return {};
    volume->prefetchOpening(index, viewport, source);
    if (stop.stop_requested())
        return {};
    // Finish any replacement read before handing the volume to the GUI.
    volume->getIndexedImageContent(index);
    volume->moveToThread(m_owner);
    return volume;
}

ImageContent VolumeManagerBuilder::thumbnail() const
{
    auto volume = create(m_path, true);
    if (!volume)
        return {};
    volume->enumerate();
    return volume->size() ? volume->readImage(volume->getIndexedFileName(0)) : ImageContent();
}
