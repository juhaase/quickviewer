#include "volumemanagerbuilder.h"
#include "fileloadersubdirectory.h"
#include "fileloaderarchive.h"
#include "imageformats.h"
#include "pagemanager.h"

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
    return std::make_unique<VolumeManager>(nullptr, std::move(loader), m_pages, m_options);
}

std::unique_ptr<VolumeManager> VolumeManagerBuilder::build(bool onlyCover) const
{
    const auto path = QDir::toNativeSeparators(VolumeManager::FullPathToVolumePath(m_path));
    const QFileInfo file(path);
    const bool image = !file.isDir() && ImageFormats::isImage(path);
    auto volume = create(image ? file.canonicalPath() : path);
    if (!volume)
        return {};
    volume->enumerate();
    if (!volume->size() && (onlyCover || volume->isArchive()))
        return {};
    if (image)
        volume->setOpenedWithSpecifiedImageFile(true);
    if (onlyCover) {
        volume->setCacheMode(VolumeManager::CoverOnly);
        volume->on_ready();
    }
    return volume;
}

VolumeManager *VolumeManagerBuilder::buildAsync(bool onlyCover) const
{
    auto volume = build(onlyCover);
    if (volume && m_pages)
        volume->moveToThread(m_pages->thread());
    return volume.release();
}

VolumeManager *VolumeManagerBuilder::buildForAssoc(QSize viewport) const
{
    const QFileInfo file(m_path);
    auto volume = create(file.canonicalPath());
    if (!volume || volume->isArchive())
        return nullptr;
    volume->enumerate();
    if (!volume->findImageByName(file.fileName(), viewport))
        return nullptr;
    // Finish the requested page before handing it to the GUI.
    volume->getIndexedImageContent(volume->pageCount());
    if (m_pages)
        volume->moveToThread(m_pages->thread());
    return volume.release();
}

ImageContent VolumeManagerBuilder::thumbnail() const
{
    auto volume = create(m_path, true);
    if (!volume)
        return {};
    volume->enumerate();
    return volume->size() ? volume->readImage(volume->getIndexedFileName(0)) : ImageContent();
}
