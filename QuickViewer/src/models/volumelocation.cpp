#include "volumelocation.h"

#include "fileloader.h"
#include "imageformats.h"

VolumeLocation VolumeLocation::parse(const QString &path)
{
    const auto separator = path.indexOf("::");
    if (separator >= 0)
        return {QDir::fromNativeSeparators(path.left(separator)), path.mid(separator + 2)};

    if (ImageFormats::isImage(path) && !IFileLoader::isArchiveFile(path)) {
        const QFileInfo file(path);
        if (!file.isDir())
            return {file.canonicalPath(), file.fileName(), true};
    }
    return {QDir::fromNativeSeparators(path), {}};
}
