#include "fileloader.h"
#include <algorithm>
#include <QImageReader>

#ifdef Q_OS_WIN
#include <Shlwapi.h>
#endif

bool IFileLoader::isImageFile(QString path)
{
    // Several page and catalog workers may query the plugins on first use.
    static const auto formats = [] {
        auto supported = QImageReader::supportedImageFormats();
        supported << "jif" << "jfif" << "jfi";
        return supported;
    }();
    return formats.contains(path.mid(path.lastIndexOf('.') + 1).toLower().toLatin1());
}

bool IFileLoader::isArchiveFile(QString path)
{
    QStringList exts = {".zip", ".7z", ".rar", ".cbr", ".cbz"};
    QString lower = path.toLower();
    foreach(const QString& e, exts) {
        if(lower.endsWith(e))
            return true;
    }
    return false;
}

bool IFileLoader::isExifJpegImageFile(QString path)
{
    QString lower = path.toLower();
    static const QStringList formats = {"jpg", "jpeg"};
    for (const auto &e : formats) {
        if(lower.endsWith(e))
            return true;
    }
    return false;
}

bool IFileLoader::isExifRawImageFile(QString path)
{
    QString lower = path.toLower();
    static const QStringList formats = {"crw", "cr2", "arw", "nef", "raf", "dng", "tif", "tiff"};
    for (const auto &e : formats) {
        if(lower.endsWith(e))
            return true;
    }
    return false;
}

bool IFileLoader::isAnimatedImageFile(QString path)
{
    QString lower = path.toLower();
    static const QStringList formats = {"gif", "apng"};
    for (const auto &e : formats) {
        if(lower.endsWith(e))
            return true;
    }
    return false;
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
    // Both archive libraries report FILETIME in 100 ns ticks since 1601.
    constexpr qint64 unixEpochMs = 11644473600000LL;
    return ticks ? QDateTime::fromMSecsSinceEpoch(qint64(ticks / 10000) - unixEpochMs) : QDateTime();
}

quint64 IFileLoader::getFileSize(QString filename) {
    return 0;
}

QDateTime IFileLoader::getFileModified(QString filename) {
    return QDateTime();
}

