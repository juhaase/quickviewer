#include "volumescan.h"
#include "viewertrace.h"

#include <QImageReader>
#include "imageformats.h"
#include "qc_init.h"
#include "volumemanagerbuilder.h"

namespace {
CatalogCover makeCover(const QString &name, const QString &path, const QImage &image, int quality)
{
    QV_TRACE(EncodeCover);
    if (image.isNull())
        return {};
    auto thumb = image.scaledToWidth(2 * THUMB_WIDTH, Qt::FastTransformation);
    thumb = thumb.scaledToWidth(THUMB_WIDTH, Qt::SmoothTransformation);
    QBuffer buffer;
    if (!buffer.open(QBuffer::WriteOnly) || !thumb.save(&buffer, "JPEG", quality))
        return {};
    return {name, QFileInfo(path), image.size(), thumb.size(), buffer.data(), QDateTime::currentDateTime()};
}

CatalogCover readCover(const QString &name, const QString &path)
{
    QV_TRACE(ReadCover);
    QFile file(path);
    if (!FileLoaderDirectory::openImage(file))
        return {};
    QImageReader reader(&file);
    if (!reader.canRead() && file.seek(0))
        reader.setFormat(ImageFormats::hint(name));
    reader.setAutoTransform(true);
    return makeCover(name, path, reader.read(), 90);
}
}

VolumeScan VolumeScan::read(const QString &path, const VolumeOptions &options)
{
    QV_TRACE(ScanVolume);
    VolumeScan volume{path, {}, {}};
    if (QFileInfo(path).isFile()) {
        const auto cover = VolumeManagerBuilder(path, options).thumbnail();
        volume.cover = makeCover(cover.path, path, cover.pixels, 85);
        return volume;
    }

    QDir dir(path);
    volume.children = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Unsorted);
    IFileLoader::sortFiles(volume.children);
    auto files = dir.entryList(QDir::Files, QDir::Unsorted);
    IFileLoader::sortFiles(files);
    for (const auto &name : std::as_const(files)) {
        if (IFileLoader::isArchiveFile(name))
            volume.children.append(name);
        else if (volume.cover.jpeg.isEmpty() && ImageFormats::isImage(name))
            volume.cover = readCover(name, dir.filePath(name));
    }
    return volume;
}
