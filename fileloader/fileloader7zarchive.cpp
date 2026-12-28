#ifdef _WIN32
#include <windows.h>
#endif
#include <limits>

#include <QtCore>
#include "fileloader7zarchive.h"
#include <lib7zip.h>

using namespace lib7zip;

static C7ZipLibrary* c7zipLib = nullptr;
static bool c7ziplib_alive = true;
QStringList FileLoader7zArchive::st_supportedArchiveFormats;

struct Qt7zFileInfo
{
    QString fileName;
    QString arcName;
    quint64 size;
    QDateTime Modified;
    qint64 offset;
    bool isDir;
    bool isCrcDefined;
    quint32 crc;
    bool isEncrypted;
};

/** Used by lib7zip to read binary streams.
 * Usually 7z archive itself.
 */
class Qt7zStreamReader : public QObject, public C7ZipInStream
{
    Q_OBJECT

private:
    //QTimer m_timer;
    QIODevice *m_inStream;
    std::string m_strFileName;
    wstring m_strFileExt;
    qint64 m_lastpos;
public:
    Qt7zStreamReader(std::string fileName, wstring extOfArchive, QObject* parent)
      : QObject(parent)
      //, m_timer(parent)
      , m_inStream(nullptr)
      , m_strFileName(fileName)
      , m_strFileExt(extOfArchive)
      , m_lastpos(0)
    {
        // connect(&m_timer, SIGNAL(timeout()), this, SLOT(onTimeout()));
        // connect(this, SIGNAL(startMyTimer()), this, SLOT(onStartTimer()));
    }

    virtual ~Qt7zStreamReader()
    {
        //m_timer.stop();
    }
    void setFile(QIODevice *inStream) {
        m_inStream = inStream;
    }
    virtual wstring GetExt() const
    {
        return m_strFileExt;
    }

    virtual int Read(void *data, unsigned int size, unsigned int *processedSize)
    {
        if (!m_inStream || reopen())
            return 1;
        auto readBytes = m_inStream->read((char*)data, size);
        emit startMyTimer();

        if (readBytes >= 0) {
            m_lastpos += readBytes;
            if (processedSize != nullptr)
                *processedSize = readBytes;

            return 0;
        }

        return 1;
    }

    virtual int Seek(__int64 offset, unsigned int seekOrigin, unsigned __int64 *newPosition)
    {
        bool result = false;
        if(!m_inStream || reopen())
            return 1;
        switch(seekOrigin) {
        case SEEK_SET:
            result = m_inStream->seek(offset);
            break;
        case SEEK_CUR:
            {
                auto pos = m_inStream->pos();
                result = m_inStream->seek(pos+offset);
                break;
            }
        case SEEK_END:
            {
                auto sz = m_inStream->size();
                result = m_inStream->seek(sz+offset);
                break;
            }
        }
        m_lastpos = m_inStream->pos();
        if(newPosition) {
            *newPosition = m_lastpos;
        }
        return result == true ? 0 : 1;
    }

    virtual int GetSize(unsigned __int64 * size)
    {
        if (size)
            *size = m_inStream->size();
        return 0;
    }
    int reopen()
    {
        if(m_inStream->isOpen()) {
            emit stopMyTimer();
        } else if(!m_inStream->open(QIODevice::ReadOnly)) {
            return 1;
        } else {
            m_inStream->seek(m_lastpos);
        }
        return 0;
    }
signals:
    void startMyTimer();
    void stopMyTimer();

public slots:
    void onStartTimer()
    {
        //m_timer.start(1000);
    }
    void onStopTimer()
    {
        //m_timer.stop();
    }
    void onTimeout()
    {
        // if(m_inStream)
        //     m_inStream->close();
    }
};

class Qt7zStreamWriter : public C7ZipOutStream
{
    QIODevice *m_outStream;
public:
    explicit Qt7zStreamWriter(QIODevice *outStream) : m_outStream(outStream) {}
    virtual int Write(const void *data, unsigned int size, unsigned int *processedSize)
    {
        auto writeBytes = m_outStream->write((char*)data, size);

        if (writeBytes >= 0)
        {
            if (processedSize != NULL)
                *processedSize = writeBytes;

            return 0;
        }

        return 1;
    }

    virtual int Seek(__int64 offset, unsigned int seekOrigin, unsigned __int64 *newPosition)
    {
        bool result = false;
        switch(seekOrigin) {
        case SEEK_SET:
            result = m_outStream->seek(offset);
            break;
        case SEEK_CUR:
            {
                qint64 pos = m_outStream->pos();
                result = m_outStream->seek(pos+offset);
                break;
            }
        case SEEK_END:
            {
                auto sz = m_outStream->size();
                result = m_outStream->seek(sz+offset);
                break;
            }
        }
        if(newPosition) {
            qint64 pos2 = m_outStream->pos();
            *newPosition = pos2;
        }
        return result == true ? 0 : 1;
    }

    virtual int SetSize(unsigned __int64)
    {
        return 0;
    }
};

static Qt7zFileInfo fromC7ZipArchiveItem(C7ZipArchiveItem& item, QString packagePath) {
    Qt7zFileInfo prop{};
    std::wstring strVal;
//    item.GetStringProperty(PropertyIndexEnum::kpidSolid, strVal);
//    prop.Comment = QString::fromStdWString(strVal);
//    item.GetStringProperty(PropertyIndexEnum::kpidCharacts, strVal);
//    prop.Characteristics = QString::fromStdWString(strVal);
//    item.GetStringProperty(PropertyIndexEnum::kpidCreatorApp, strVal);
//    prop.CreatorApplication = QString::fromStdWString(strVal);
//    item.GetStringProperty(PropertyIndexEnum::kpidVolumeName, strVal);
//    prop.Label = QString::fromStdWString(strVal);
    item.GetStringProperty(PropertyIndexEnum::kpidPath, strVal);
    QString filename = QString::fromStdWString(strVal);
    prop.fileName = QDir::fromNativeSeparators(filename);
    prop.arcName = packagePath;
//    item.GetStringProperty(PropertyIndexEnum::kpidUser, strVal);
//    prop.User = QString::fromStdWString(strVal);
//    item.GetStringProperty(PropertyIndexEnum::kpidGroup, strVal);
//    prop.Group = QString::fromStdWString(strVal);

    uint64_t uintval = 0;
    item.GetUInt64Property(PropertyIndexEnum::kpidSize, uintval);
    prop.size = uintval;
//    item.GetUInt64Property(PropertyIndexEnum::kpidPackSize, prop.PackSize);
//    item.GetUInt64Property(PropertyIndexEnum::kpidAttrib, prop.Attributes);
//    item.GetUInt64Property(PropertyIndexEnum::kpidPhySize, prop.PhysicalSize);
//    item.GetUInt64Property(PropertyIndexEnum::kpidHeadersSize, prop.HeadersSize);
    item.GetUInt64Property(PropertyIndexEnum::kpidChecksum, uintval);
    prop.crc = quint32(uintval);
    prop.isCrcDefined = false;
//    item.GetUInt64Property(PropertyIndexEnum::kpidTotalSize, prop.TotalSize);
//    item.GetUInt64Property(PropertyIndexEnum::kpidFreeSpace, prop.FreeSpace);
//    item.GetUInt64Property(PropertyIndexEnum::kpidClusterSize, prop.ClusterSize);

//    item.GetFileTimeProperty(PropertyIndexEnum::kpidCTime, prop.Created);
//    item.GetFileTimeProperty(PropertyIndexEnum::kpidATime, prop.Accessed);
    unsigned __int64 mtime = 0;
    if (item.GetFileTimeProperty(PropertyIndexEnum::kpidMTime, mtime)) {
        prop.Modified = IFileLoader::fromFileTime(mtime);
    }

//    item.GetBoolProperty(PropertyIndexEnum::kpidSolid, prop.IsSolid);
    item.GetBoolProperty(PropertyIndexEnum::kpidEncrypted, prop.isEncrypted);
    item.GetBoolProperty(PropertyIndexEnum::kpidIsDir, prop.isDir);
    return prop;
}

/**
 * Unzip the 7z archive using lib7zip.
 * In the case of a solid, it is expanded in the temp directory and then re-read if necessary.
 */
class FileLoader7zArchivePrivate : public QObject
{
    Q_OBJECT

public:
    QString m_packagePath;
    C7ZipArchive* m_pArchive;
    Qt7zStreamReader stream;
    QMap<QString, Qt7zFileInfo> m_fileinfomap;
    QTemporaryFile m_tempFile;
    QList<Qt7zFileInfo> m_fileInfoList;
    QHash<QString, uint32_t> m_fileNameToIndex;
    QFile m_archiveFile;
    QString m_cachePath;

    FileLoader7zArchivePrivate(QString sevenzippath, QString extensionOfFile, QObject* parent)
        : QObject(parent)
        , m_packagePath(sevenzippath)
        , m_pArchive(nullptr)
        , stream(sevenzippath.toStdString(), extensionOfFile.toStdWString(), this)
    {
        m_archiveFile.setFileName(sevenzippath);
        //qDebug() << m_archiveFile;
        if(!m_archiveFile.open(QIODevice::ReadOnly)) {
            m_pArchive = nullptr;
            return;
        }
        stream.setFile(&m_archiveFile);
        if (!c7ziplib_alive || !c7zipLib || !c7zipLib->OpenArchive(&stream, &m_pArchive)) {
            m_pArchive = nullptr;
            return;
        }
        unsigned int numItems = 0;

        m_pArchive->GetItemCount(&numItems);

        for (unsigned int i = 0; i < numItems; ++i) {
            C7ZipArchiveItem *item = nullptr;
            if (!m_pArchive->GetItemInfo(i, &item) || !item) {
                // Extraction indices must remain aligned with the metadata.
                m_fileInfoList.clear();
                m_fileNameToIndex.clear();
                delete m_pArchive;
                m_pArchive = nullptr;
                return;
            }
            const auto info = fromC7ZipArchiveItem(*item, m_packagePath);
            m_fileInfoList.append(info);
            m_fileNameToIndex.insert(info.fileName, i);
        }
    }

    ~FileLoader7zArchivePrivate() override
    {
        delete m_pArchive;
    }

    bool isSolid() {
        if(!m_pArchive)
            return false;
        bool bSolid = false;
        m_pArchive->GetBoolProperty(PropertyIndexEnum::kpidSolid, bSolid);
        return bSolid;
    }
    bool hasExtractedFiles() {
        return !m_cachePath.isEmpty();
    }
    bool extractFile(const QString &name, QIODevice *outStream)
    {
        if (!outStream || !outStream->isWritable()) {
            qWarning() << "Qt7z: Extract output stream is null or not writable!";
            return false;
        }

        if (m_pArchive == nullptr) {
            qWarning() << "Qt7z: The archive is not loaded!";
            return false;
        }

        const auto indexIt = m_fileNameToIndex.constFind(name);
        if (indexIt == m_fileNameToIndex.cend())
            return false;
        const uint32_t index = *indexIt;
        if (hasExtractedFiles()) {
            // Each prefetch worker needs its own file position.
            const auto &info = m_fileInfoList.at(index);
            QFile file(m_cachePath);
            if (!file.open(QIODevice::ReadOnly) || !file.seek(info.offset))
                return false;
            const auto bytes = file.read(qint64(info.size));
            return quint64(bytes.size()) == info.size && outStream->write(bytes) == bytes.size();
        }
        Qt7zStreamWriter writer(outStream);
        return m_pArchive->Extract(index, &writer);
    }

    void cacheSolidArchive()
    {
        // lib7zip's ExtractAll writes all entries to a single stream without
        // callbacks between files. Keep their uncompressed offsets in order.
        unsigned int count = 0;
        if (!m_pArchive->GetItemCount(&count) || count != m_fileInfoList.size())
            return;
        qint64 total = 0;
        for (auto &info : m_fileInfoList) {
            if (info.isEncrypted || info.size > quint64(std::numeric_limits<qint64>::max() - total))
                return;
            info.offset = total;
            total += qint64(info.size);
        }
        if (!m_tempFile.open())
            return;
        Qt7zStreamWriter writer(&m_tempFile);
        if (m_pArchive->ExtractAll(&writer) && m_tempFile.flush() && m_tempFile.size() == total)
            m_cachePath = m_tempFile.fileName();
        m_tempFile.close();
    }
};

bool FileLoader7zArchive::initializeLib()
{
    if(!c7zipLib) {
        c7zipLib = new C7ZipLibrary();
        c7ziplib_alive = c7zipLib->Initialize();

        // enumrate archive formats
        std::vector<wstring> formats;
        c7zipLib->GetSupportedExts(formats);
        for(const wstring& x : formats) {
            st_supportedArchiveFormats << QString::fromStdWString(x);
        }

        return c7ziplib_alive;
    }
    return false;
}

bool FileLoader7zArchive::isInitialized()
{
    return c7zipLib && c7ziplib_alive;
}

void FileLoader7zArchive::uninitializeLib()
{
    if(c7zipLib) {
        delete c7zipLib;
        c7zipLib = nullptr;
    }
}

FileLoader7zArchive::FileLoader7zArchive(QObject* parent, QString sevenzippath, QString extensionOfFile, bool extractSolidArchiveToTemporaryDir)
    : IFileLoader(parent)
    , d(new FileLoader7zArchivePrivate(sevenzippath, extensionOfFile, this))
    , m_volumepath(sevenzippath)
    , m_valid(d->m_pArchive != nullptr)
    , m_cacheMode(InflateNoCached)
    , m_extractSolidArchiveToTemporaryDir(extractSolidArchiveToTemporaryDir)
    , m_temp(nullptr)
{
    initialize();
}

QStringList FileLoader7zArchive::contents()
{
    return m_imageFileList;
}

void FileLoader7zArchive::initialize()
{
    for (const auto &info : std::as_const(d->m_fileInfoList)) {
        if (info.isDir)
            continue;
        // A path identifies one page. Match the last entry selected by extraction,
        // keeping every physical entry in m_fileInfoList for solid block offsets.
        const auto &name = info.fileName;
        if (!d->m_fileinfomap.contains(name)) {
            if (IFileLoader::isImageFile(name))
                m_imageFileList.append(name);
            else if (IFileLoader::isArchiveFile(name))
                m_subArchiveList.append(name);
            else
                continue;
        }
        d->m_fileinfomap.insert(name, info);
    }
    IFileLoader::sortFiles(m_imageFileList);
    IFileLoader::sortFiles(m_subArchiveList);
    if (m_extractSolidArchiveToTemporaryDir && !m_imageFileList.isEmpty() && d->isSolid()) {
        d->cacheSolidArchive();
        if (d->hasExtractedFiles())
            m_cacheMode = InflateCached;
    }
}

QByteArray FileLoader7zArchive::getFile(QString name, QMutex& mutex)
{
    QMutexLocker lock(d->hasExtractedFiles() ? nullptr : &mutex);
    if (!m_imageFileList.contains(name))
        return {};
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly) || !d->extractFile(name, &buffer)
        || quint64(bytes.size()) != getFileSize(name))
        return {};
    return bytes;
}

quint64 FileLoader7zArchive::getFileSize(QString filename)
{
    return d->m_fileinfomap.value(filename).size;
}

QDateTime FileLoader7zArchive::getFileModified(QString filename)
{
    return d->m_fileinfomap.value(filename).Modified;
}

FileLoader7zArchive::~FileLoader7zArchive() = default;

#include "fileloader7zarchive.moc"
