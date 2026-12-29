#include "imageformats.h"
#include "volumemanagerbuilder.h"
#include "fileloaderdirectory.h"
#include "fileloadersubdirectory.h"
#include "fileloaderarchive.h"
#include "pagemanager.h"
#include "qvapplication.h"

VolumeManager* VolumeManagerBuilder::CreateVolume(QObject* parent, QString path, PageManager* pageManager, bool thumbnail)
{
    QDir dir(path);

    //    if(dir.exists() && dir.entryList(QDir::Files, QDir::Name).size() > 0) {
    if(dir.exists()) {
        return new VolumeManager(parent, qApp->ShowSubfolders() ? new FileLoaderSubDirectory(parent, path) : new FileLoaderDirectory(parent, path), pageManager);
    }

    if (IFileLoader::isArchiveFile(path)) {
        auto *archive = new FileLoaderArchive(parent, path, !thumbnail && qApp->ExtractSolidArchiveToTemporaryDir());
        return new VolumeManager(parent, archive, pageManager);
    }
    if(ImageFormats::isImage(path)) {
        dir.cdUp();
        QString dirpath = dir.canonicalPath();
        VolumeManager* fvd = new VolumeManager(parent, qApp->ShowSubfolders() ? new FileLoaderSubDirectory(parent, dirpath) : new FileLoaderDirectory(parent, dirpath), pageManager);
        fvd->findImageByName(path.mid(dirpath.length()+1));
        fvd->setOpenedWithSpecifiedImageFile(true);
        return fvd;
    }
    return nullptr;
}

VolumeManagerBuilder::VolumeManagerBuilder(QString path, PageManager *pageManager)
    : QObject(nullptr)
    , Path(path)
    , m_pageManager(pageManager)
    , m_volumeManager(nullptr)
{
//    connect(&m_watcher, SIGNAL(finished()), this, SLOT(on_enumerated()));
}

VolumeManager *VolumeManagerBuilder::build(bool onlyCover)
{
    const auto pathbase = QDir::toNativeSeparators(VolumeManager::FullPathToVolumePath(Path));
    if(!(m_volumeManager = CreateVolume(nullptr, pathbase, m_pageManager)))
        return m_volumeManager;
    m_volumeManager->enumerate();
    if(m_volumeManager->size() == 0 && (onlyCover || m_volumeManager->isArchive())) {
        delete m_volumeManager;
        return m_volumeManager = nullptr;
    }
    VolumeManager::CacheMode mode = onlyCover ? VolumeManager::CoverOnly : VolumeManager::Normal;
    m_volumeManager->setCacheMode(mode);
    if (onlyCover)
        m_volumeManager->on_ready();
    return m_volumeManager;
}

VolumeManager* VolumeManagerBuilder::buildAsync(QString path, PageManager* manager, bool onlyCover)
{
    VolumeManagerBuilder builder(path, manager);
    auto *volume = builder.build(onlyCover);
    if (volume && manager)
        volume->moveToThread(manager->thread());
    return volume;
}

VolumeManager *VolumeManagerBuilder::buildForAssoc(QSize viewport)
{
    QDir dir(QDir::toNativeSeparators(Path));
    dir.cdUp();
    m_subfilename = QFileInfo(Path).fileName();
    if(!(m_volumeManager = CreateVolume(nullptr, dir.canonicalPath(), m_pageManager)))
        return m_volumeManager;
    if(m_volumeManager->isArchive()) {
        delete m_volumeManager;
        return m_volumeManager = nullptr;
    }

    m_volumeManager->enumerate();
    if (!m_volumeManager->findImageByName(m_subfilename, viewport)) {
        delete m_volumeManager;
        return m_volumeManager = nullptr;
    }
    Ic = m_volumeManager->currentImage();
    if (m_pageManager)
        m_volumeManager->moveToThread(m_pageManager->thread());

    return m_volumeManager;
}

ImageContent VolumeManagerBuilder::thumbnail()
{
    if(!(m_volumeManager = CreateVolume(nullptr, Path, m_pageManager, true)))
        return ImageContent();
    m_volumeManager->setCacheMode(VolumeManager::CreateThumbnail);
    m_volumeManager->on_ready();
    auto ic = m_volumeManager->currentImage();
    delete m_volumeManager;
    return ic;
}
