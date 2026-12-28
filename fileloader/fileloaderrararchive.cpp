#include "fileloaderrararchive.h"
#include "rarextractor.h"

FileLoaderRarArchive::FileLoaderRarArchive(QObject* parent, QString rarpath)
    : IFileLoader(parent)
    , m_volumepath(rarpath)
    , m_valid(false)
    , d(new RarExtractor(rarpath))
{
    m_valid = d->open(RarExtractor::OpenModeList, "");
}

FileLoaderRarArchive::~FileLoaderRarArchive() = default;

QStringList FileLoaderRarArchive::contents()
{
    if(m_imageFileList.empty())
        initialize();
    return m_imageFileList;
}

void FileLoaderRarArchive::initialize()
{
    foreach(const QString& name, d->fileNameList()) {
        QString filename = QDir::toNativeSeparators(name);
        if(IFileLoader::isImageFile(filename)) {
            m_imageFileList.append(filename);
        } else if(IFileLoader::isArchiveFile(filename)) {
            m_subArchiveList.append(filename);
        }
    }
    IFileLoader::sortFiles(m_imageFileList);
    IFileLoader::sortFiles(m_subArchiveList);
}

QByteArray FileLoaderRarArchive::getFile(QString name, QMutex& mutex)
{
    QByteArray bytes;
    mutex.lock();
    if(m_imageFileList.contains(name)) {
        bytes = d->fileData(name);
    }
    mutex.unlock();
    return bytes;
}

