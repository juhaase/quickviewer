#include "qvimagemetadata.h"
#include "volumemanager.h"

QvImageMetadata::QvImageMetadata(VolumeManager *volume, QString filename)
    :QObject (volume)
{
    m_volume = volume;
    m_filename = filename;
}

QDateTime QvImageMetadata::getMTime()
{
    if(m_volume->isArchive()) {
        return m_volume->FileLoader()->getFileModified(m_filename);
    }
    if(m_info.fileName().isEmpty())
        initFileInfo();
    return m_info.lastModified();
}

qint64 QvImageMetadata::getFileSize()
{
    if(m_volume->isArchive()) {
        return m_volume->FileLoader()->getFileSize(m_filename);
    }
    if(m_info.fileName().isEmpty())
        initFileInfo();
    return m_info.size();
}

QSize QvImageMetadata::getDimension()
{
    if(!m_dimension.isEmpty())
        return m_dimension;
    QByteArray bytes = m_volume->loadByteArrayByName(m_filename);
    QBuffer buffer(&bytes);
    const auto suffix = IFileLoader::isExifJpegImageFile(m_filename)
        ? QByteArray("jpg") : QFileInfo(m_filename).suffix().toLower().toLatin1();
    QImageReader reader(&buffer, suffix);
    if (!reader.canRead())
        reader.setFormat({});
    m_dimension = reader.size();
    if (reader.transformation().testFlag(QImageIOHandler::TransformationRotate90))
        m_dimension.transpose();
    return m_dimension;
}

void QvImageMetadata::initFileInfo()
{
    if(!m_volume->isArchive())
        m_info = QFileInfo(m_volume->getPathByFileName(m_filename));
}
