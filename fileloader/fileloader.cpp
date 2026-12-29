#include "fileloader.h"
#include <algorithm>
#include <QImageReader>

#ifdef Q_OS_WIN
#include <Shlwapi.h>
#endif

const QStringList &IFileLoader::imageExtensions()
{
    // One snapshot of the installed readers for the picker, pages and catalog.
    static const auto formats = [] {
        QStringList result;
        const auto supported = QImageReader::supportedImageFormats();
        for (const auto &format : supported)
            result.append(QString::fromLatin1(format).toLower());
        if (result.contains("jpg") || result.contains("jpeg"))
            result << "jif" << "jfif" << "jfi";
        result.removeDuplicates();
        result.sort();
        return result;
    }();
    return formats;
}

bool IFileLoader::isImageFile(QString path)
{
    return imageExtensions().contains(QFileInfo(path).suffix().toLower());
}

const QStringList &IFileLoader::archiveExtensions()
{
    static const QStringList extensions = {
        "zip", "cbz", "7z", "cb7", "rar", "cbr", "cab", "tar", "tar.gz", "tgz",
        "tar.bz2", "tbz2", "tbz", "tar.xz", "txz", "tar.lzma", "tar.z", "7z.001",
        "zip.001", "lha", "lzh", "iso", "ar", "cpio"
    };
    return extensions;
}

bool IFileLoader::isArchiveFile(QString path)
{
    const auto name = path.toLower();
    for (const auto &ext : archiveExtensions()) {
        if (name.endsWith('.' + ext)) {
            static const QRegularExpression part(R"(\.part(\d+)\.rar$)");
            if (ext != "rar")
                return true;
            const auto match = part.match(name);
            return !match.hasMatch() || match.captured(1).toInt() == 1;
        }
    }
    return false;
}

bool IFileLoader::isExifJpegImageFile(QString path)
{
    static const QStringList formats = {"jpg", "jpeg", "jif", "jfif", "jfi"};
    return formats.contains(QFileInfo(path).suffix().toLower());
}

bool IFileLoader::isExifRawImageFile(QString path)
{
    static const QStringList formats = {"crw", "cr2", "arw", "nef", "raf", "dng", "tif", "tiff"};
    return formats.contains(QFileInfo(path).suffix().toLower());
}

bool IFileLoader::isAnimatedImageFile(QString path)
{
    const auto suffix = QFileInfo(path).suffix().toLower();
    return suffix == "gif" || suffix == "apng";
}

void IFileLoader::sortFiles(QStringList &filenames)
{
//    qSort(filenames.begin(), filenames.end(), caseInsensitiveLessThan);
    std::sort(filenames.begin(), filenames.end(), caseInsensitiveLessThan);
}

#ifdef Q_OS_WIN
// Windows Filename sorting is not usual caseInsensitive, so call Win32Api
// to see https://msdn.microsoft.com/ja-jp/library/windows/desktop/bb759947(v=vs.85).aspx
bool IFileLoader::caseInsensitiveLessThan(const QString &s1, const QString &s2)
{
    std::wstring ss1(s1.toStdWString());
    std::wstring ss2(s2.toStdWString());
    return ::StrCmpLogicalW(ss1.c_str(), ss2.c_str()) < 0;
}
#else
bool IFileLoader::caseInsensitiveLessThan(const QString &s1, const QString &s2)
{
    return s1.toLower() < s2.toLower();
}
#endif

QDateTime IFileLoader::fromFileTime(quint64 ticks)
{
    // The solid RAR4 reader reports FILETIME in 100 ns ticks since 1601.
    constexpr qint64 unixEpochMs = 11644473600000LL;
    return ticks ? QDateTime::fromMSecsSinceEpoch(qint64(ticks / 10000) - unixEpochMs) : QDateTime();
}

quint64 IFileLoader::getFileSize(QString filename) {
    return 0;
}

QDateTime IFileLoader::getFileModified(QString filename) {
    return QDateTime();
}

