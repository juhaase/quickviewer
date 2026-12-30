#include "fileoperator.h"

FileOperator::Result FileOperator::transfer(const Transfer &request)
{
    const QFileInfo source(request.source);
    const QDir folder(request.folder);
    if (!source.isAbsolute() || !source.isFile() || source.isSymLink())
        return {Failure::Changed, {}, {}};
    if (request.folder.isEmpty() || !folder.isAbsolute() || !folder.exists())
        return {Failure::InvalidFolder, {}, {}};
    if (folder == source.absoluteDir())
        return {Failure::SameFolder, {}, {}};

    // Both QFile operations refuse an existing destination, including when
    // another process creates it between our name check and the operation.
    // QFile::rename handles cross-volume moves and keeps the original on error.
    auto target = folder.filePath(source.fileName());
    const auto suffix = source.suffix().isEmpty() ? QString() : "." + source.suffix();
    for (int copy = 2; ; ++copy) {
        const QFileInfo existing(target);
        if (!existing.exists() && !existing.isSymLink())
            break;
        target = folder.filePath(source.completeBaseName() + " (" + QString::number(copy) + ")" + suffix);
    }
    if (FileLoaderDirectory::currentVersion(request.source) != request.expected)
        return {Failure::Changed, {}, {}};
    QFile file(request.source);
    const bool ok = request.mode == Mode::Copy ? file.copy(target) : file.rename(target);
    if (!ok)
        return {Failure::FileError, target, file.errorString()};
    return {Failure::None, target, {}};
}
