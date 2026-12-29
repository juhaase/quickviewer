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

std::unique_ptr<VolumeManager> VolumeManagerBuilder::buildForAssoc(const QString &member, QSize viewport) const
{
    // A file association supplies an exact filename. Start its read and
    // decode before enumerating siblings or creating speculative work.
    const auto path = QDir(m_path).absoluteFilePath(member);
    const auto version = FileLoaderDirectory::currentVersion(path);
    VolumeManager::ImageJob requested;
    if (version) {
        if (m_options.decoder.effect >= qvEnums::UsingFixedShader)
            viewport = {};
        requested = QtConcurrent::run([decoder = m_options.decoder, member, path, viewport] {
            QV_TRACE(DirectoryJob);
            return decoder.decode(member, FileLoaderDirectory::readFile(path), viewport);
        });
    }
    auto volume = build(false);
    const int index = volume && !volume->isArchive() ? volume->indexOf(member) : -1;
    if (index < 0) {
        if (version)
            requested.cancel();
        return nullptr;
    }
    if (version)
        volume->adoptOpening(member, *version, std::move(requested));
    volume->prefetch(index, Prefetch::Opening, viewport);
    // Finish the requested page before handing it to the GUI.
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
