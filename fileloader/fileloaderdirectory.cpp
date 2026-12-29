#include "imageformats.h"
#include "fileloaderdirectory.h"

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <fcntl.h>
#include <io.h>
#endif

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
}

FileLoaderDirectory::Version FileLoaderDirectory::version(const QFileInfo &info)
{
    // The version is an instant. Avoid a local-time conversion for every
    // entry scanned and every cache hit, including at a daylight-saving fold.
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    return {info.size(), info.lastModified(QTimeZone::UTC).toMSecsSinceEpoch()};
#else
    return {info.size(), info.lastModified().toMSecsSinceEpoch()};
#endif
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
            } else if (ImageFormats::isImage(name)) {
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

bool FileLoaderDirectory::openImage(QFile &file)
{
#ifdef Q_OS_WIN
    // Editors often save to a sibling file and replace the old name. Keep
    // reading this version while allowing a replacement on the next open.
    QString path = QDir::toNativeSeparators(QFileInfo(file).absoluteFilePath());
    if (path.size() >= MAX_PATH && !path.startsWith("\\\\?\\")) {
        path = path.startsWith("\\\\") ? "\\\\?\\UNC\\" + path.mid(2) : "\\\\?\\" + path;
    }
    const auto handle = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_RDONLY | _O_BINARY);
    if (fd < 0) {
        CloseHandle(handle);
        return false;
    }
    if (file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle))
        return true;
    _close(fd);
    return false;
#else
    return file.open(QIODevice::ReadOnly);
#endif
}

QByteArray FileLoaderDirectory::readFile(const QString &path)
{
    QFile file(path);
    if (!openImage(file))
        return {};
    return file.readAll();
}
