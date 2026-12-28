#include "fileloaderdirectory.h"

FileLoaderDirectory::FileLoaderDirectory(QObject *parent, QString path, bool recursive)
    : IFileLoader(parent)
    , m_volumepath(path)
    , m_directory(path)
    , m_valid(m_directory.exists())
    , m_recursive(recursive)
{
    if (!m_valid)
        return;

    // Follow single-child wrappers only on open. An emptied folder must
    // stay open at the same path even when it contains a child folder.
    if (!recursive) {
        while (m_directory.isEmpty(QDir::Files)) {
            const auto children = m_directory.entryInfoList(QDir::AllDirs | QDir::NoDotAndDotDot, QDir::Unsorted);
            if (children.size() != 1 || children.first().isSymLink() || children.first().isJunction()
                    || !m_directory.cd(children.first().fileName()))
                break;
        }
    }
    m_listing = scan(m_directory.path(), recursive);
    emit loadFinished();
}

FileLoaderDirectory::Version FileLoaderDirectory::version(const QFileInfo &info)
{
    return {info.size(), info.lastModified().toMSecsSinceEpoch()};
}

FileLoaderDirectory::Listing FileLoaderDirectory::scan(const QString &path, bool recursive)
{
    Listing listing;
    const QDir root(path);
    QStringList pending{QString()};
    while (!pending.isEmpty()) {
        const auto prefix = pending.takeLast();
        const QDir folder(root.absoluteFilePath(prefix));
        listing.directories.append(folder.absolutePath());
        const auto entries = folder.entryInfoList(QDir::Files | QDir::AllDirs | QDir::NoDotAndDotDot,
                                                  QDir::Unsorted);
        QStringList images, children;
        for (const auto &info : entries) {
            const auto name = info.fileName();
            if (info.isDir()) {
                if (!recursive)
                    listing.subArchives.append(name);
                else if (!info.isSymLink() && !info.isJunction())
                    children.append(name);
            } else if (isImageFile(name)) {
                const auto relative = QDir::toNativeSeparators(prefix + name);
                images.append(relative);
                listing.versions.insert(relative, version(info));
            } else if (!recursive && isArchiveFile(name)) {
                listing.subArchives.append(name);
            }
        }
        sortFiles(images);
        listing.images += images;
        sortFiles(children);
        for (auto it = children.crbegin(); it != children.crend(); ++it)
            pending.append(prefix + *it + '/');
    }
    sortFiles(listing.subArchives);
    return listing;
}

QByteArray FileLoaderDirectory::getFile(QString name, QMutex &)
{
    return readFile(m_directory.absoluteFilePath(name));
}

QByteArray FileLoaderDirectory::readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}
