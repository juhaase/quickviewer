#include "imageformats.h"
#include "fileloaderarchive.h"

#include <archive.h>
#include <archive_entry.h>
#include <unarr.h>
#include <limits>
#include <memory>
#include <zlib.h>
#include <contrib/infback9/infback9.h>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
constexpr int blockSize = 64 * 1024;

QStringList partsOf(const QString &path)
{
    QStringList parts{path};
    static const QRegularExpression firstPart(
        R"((?:\.part(0*1)\.rar|\.(?:7z|zip)\.(001))$)", QRegularExpression::CaseInsensitiveOption);
    const auto match = firstPart.match(path);
    if (!match.hasMatch())
        return parts;
    const int group = match.capturedStart(1) >= 0 ? 1 : 2;
    const auto width = match.capturedLength(group);
    for (int i = 2; ; ++i) {
        QString next = path;
        next.replace(match.capturedStart(group), width, QString::number(i).rightJustified(width, '0'));
        if (!QFileInfo(next).isFile())
            break;
        parts.append(next);
    }
    return parts;
}

using Reader = std::unique_ptr<archive, decltype(&archive_read_free)>;

Reader openArchive(const QStringList &parts)
{
    Reader reader(archive_read_new(), archive_read_free);
    auto *a = reader.get();
    if (!a)
        return reader;
    archive_read_support_format_zip(a);
    archive_read_support_format_7zip(a);
    archive_read_support_format_rar(a);
    archive_read_support_format_rar5(a);
    archive_read_support_format_cab(a);
    archive_read_support_format_tar(a);
    archive_read_support_format_lha(a);
    archive_read_support_format_iso9660(a);
    archive_read_support_format_ar(a);
    archive_read_support_format_cpio(a);
    archive_read_support_filter_gzip(a);
    archive_read_support_filter_bzip2(a);
    archive_read_support_filter_xz(a);
    archive_read_support_filter_lzma(a);
    archive_read_support_filter_compress(a);
#ifdef Q_OS_WIN
    // Only applies when the ZIP has no UTF-8 flag or Unicode path field.
    const auto charset = "CP" + QByteArray::number(GetOEMCP());
    archive_read_set_format_option(a, "zip", "hdrcharset", charset.constData());
    QList<const wchar_t *> names;
    for (const auto &part : parts)
        names.append(reinterpret_cast<const wchar_t *>(part.utf16()));
    names.append(nullptr);
    const int status = archive_read_open_filenames_w(a, names.data(), blockSize);
#else
    QList<QByteArray> encoded;
    QList<const char *> names;
    for (const auto &part : parts) {
        encoded.append(QFile::encodeName(part));
        names.append(encoded.last().constData());
    }
    names.append(nullptr);
    const int status = archive_read_open_filenames(a, names.data(), blockSize);
#endif
    if (status != ARCHIVE_OK)
        reader.reset();
    return reader;
}

QString entryName(archive_entry *entry)
{
    if (const auto *name = archive_entry_pathname_w(entry))
        return QDir::fromNativeSeparators(QString::fromWCharArray(name));
    return QDir::fromNativeSeparators(QString::fromUtf8(archive_entry_pathname_utf8(entry)));
}

bool readPage(archive *reader, QIODevice &output, qint64 size)
{
    QByteArray buffer(blockSize, Qt::Uninitialized);
    for (;;) {
        const auto n = archive_read_data(reader, buffer.data(), blockSize);
        if (!n)
            return size == 0;
        if (n < 0 || n > size || output.write(buffer.constData(), n) != n)
            return false;
        size -= n;
    }
}

// libarchive indexes ZIP method 9 but does not decompress its data. Feed
// only the current, unencrypted member to zlib's dedicated Deflate64 decoder.
QByteArray readDeflate64(const QString &path, qint64 offset, qint64 size)
{
    struct Input {
        QFile file;
        QByteArray buffer{blockSize, Qt::Uninitialized};
    } input;
    input.file.setFileName(path);
    if (offset < 0 || !input.file.open(QIODevice::ReadOnly) || !input.file.seek(offset))
        return {};
    auto read = [](void *context, z_const unsigned char **data) -> unsigned {
        auto &in = *static_cast<Input *>(context);
        *data = reinterpret_cast<unsigned char *>(in.buffer.data());
        return unsigned(qMax<qint64>(0, in.file.read(in.buffer.data(), blockSize)));
    };
    struct Output {
        QByteArray data;
        qint64 remaining;
    } output{{}, size};
    auto write = [](void *context, unsigned char *data, unsigned length) -> int {
        auto &out = *static_cast<Output *>(context);
        if (length > out.remaining)
            return 1;
        out.data.append(reinterpret_cast<const char *>(data), length);
        out.remaining -= length;
        return 0;
    };
    z_stream stream{};
    QByteArray window(blockSize, Qt::Uninitialized);
    if (inflateBack9Init(&stream, reinterpret_cast<unsigned char *>(window.data())) != Z_OK)
        return {};
    const int result = inflateBack9(&stream, read, &input, write, &output);
    inflateBack9End(&stream);
    if (result != Z_STREAM_END || output.remaining)
        return {};
    return output.data;
}

struct SolidRar {
    std::unique_ptr<ar_stream, decltype(&ar_close)> stream;
    std::unique_ptr<ar_archive, decltype(&ar_close_archive)> book;

    explicit SolidRar(const QString &path)
#ifdef Q_OS_WIN
        : stream(ar_open_file_w(reinterpret_cast<const wchar_t *>(path.utf16())), ar_close)
#else
        : stream(ar_open_file(QFile::encodeName(path).constData()), ar_close)
#endif
        , book(stream ? ar_open_rar_archive(stream.get()) : nullptr, ar_close_archive)
    {}

    QString name() const
    {
        return QDir::fromNativeSeparators(QString::fromUtf8(ar_entry_get_name(book.get())));
    }
};
}

FileLoaderArchive::FileLoaderArchive(QObject *parent, const QString &path, bool cacheSolid)
    : IFileLoader(parent), m_path(path), m_parts(partsOf(path))
{
    m_valid = scan(cacheSolid);
    if (!m_valid) {
        m_entries.clear();
        m_images.clear();
        m_books.clear();
    }
    sortFiles(m_images);
    sortFiles(m_books);
}

void FileLoaderArchive::addEntry(const QString &name, const Entry &entry)
{
    // One visible page per path. Use the same last entry for bytes and metadata.
    if (!m_entries.contains(name)) {
        if (ImageFormats::isImage(name))
            m_images.append(name);
        else if (isArchiveFile(name))
            m_books.append(name);
        else
            return;
    }
    m_entries.insert(name, entry);
}

bool FileLoaderArchive::scan(bool cacheSolid)
{
    auto reader = openArchive(m_parts);
    auto *a = reader.get();
    if (!a)
        return false;
    std::unique_ptr<QTemporaryFile> cache;
    archive_entry *header = nullptr;
    for (qint64 index = 0; ; ++index) {
        const int status = archive_read_next_header(a, &header);
        if (status == ARCHIVE_EOF)
            break;
        if ((status != ARCHIVE_OK && status != ARCHIVE_WARN) || !header) {
            if (archive_format(a) == ARCHIVE_FORMAT_RAR && m_parts.size() == 1
                && QByteArray(archive_error_string(a)).contains("solid archive"))
                return scanSolidRar();
            return false;
        }
        if (archive_entry_filetype(header) != AE_IFREG || archive_entry_is_encrypted(header)
            || archive_entry_size(header) < 0)
            continue;
        const auto name = entryName(header);
        Entry entry{index, archive_entry_size(header), {}};
        if (archive_entry_mtime_is_set(header)) {
            entry.modified = QDateTime::fromSecsSinceEpoch(archive_entry_mtime(header))
                                 .addMSecs(archive_entry_mtime_nsec(header) / 1000000);
        }
        // A 7z block can span pages and intervening non-images. Stream only
        // images into one private file, independent of the member paths.
        if (cacheSolid && archive_format(a) == ARCHIVE_FORMAT_7ZIP && ImageFormats::isImage(name)) {
            if (!cache)
                cache = std::make_unique<QTemporaryFile>();
            entry.offset = cache->isOpen() ? cache->pos() : 0;
            if ((!cache->isOpen() && !cache->open()) || !readPage(a, *cache, entry.size)) {
                cacheSolid = false;
                cache.reset();
            }
        }
        addEntry(name, entry);
    }
    // Each ZIP reader has its own file handle and decompressor. Limit
    // overlapping copies of the central directory on large books.
    if (archive_format(a) == ARCHIVE_FORMAT_ZIP)
        m_readers.release();
    if (cache && cache->flush()) {
        m_cachePath = cache->fileName();
        cache->close();
        // Keep the temporary file with the loader when a prefetched book
        // moves from its worker thread to the GUI.
        cache.release()->setParent(this);
    }
    return true;
}

bool FileLoaderArchive::scanSolidRar()
{
    SolidRar reader(m_path);
    auto *book = reader.book.get();
    if (!book)
        return false;
    m_entries.clear();
    m_images.clear();
    m_books.clear();
    m_solidRar = true;
    while (ar_parse_entry(book)) {
        const auto size = ar_entry_get_size(book);
        if (size > size_t((std::numeric_limits<qint64>::max)()))
            return false;
        addEntry(reader.name(), {ar_entry_get_offset(book), qint64(size),
                                 fromFileTime(ar_entry_get_filetime(book))});
    }
    return ar_at_eof(book);
}

QByteArray FileLoaderArchive::getFile(QString name)
{
    const auto it = m_entries.constFind(name);
    if (it == m_entries.cend())
        return {};
    QSemaphoreReleaser release;
    if (m_cachePath.isEmpty()) {
        m_readers.acquire();
        release = QSemaphoreReleaser(m_readers);
    }
    return it->read(name, m_path, m_parts, m_cachePath, m_solidRar);
}

std::function<QByteArray()> FileLoaderArchive::detachedRead(const QString &name) const
{
    return [entry = m_entries.value(name), name, path = m_path, parts = m_parts,
            cache = m_cachePath, solid = m_solidRar] {
        return entry.read(name, path, parts, cache, solid);
    };
}

QByteArray FileLoaderArchive::Entry::read(const QString &name, const QString &path,
                                         const QStringList &parts, const QString &cachePath, bool solidRar) const
{
    if (!ImageFormats::isImage(name) || size <= 0 || size > QByteArray::maxSize())
        return {};
    if (!cachePath.isEmpty()) {
        QFile file(cachePath);
        if (!file.open(QIODevice::ReadOnly) || !file.seek(offset))
            return {};
        const auto bytes = file.read(size);
        return bytes.size() == size ? bytes : QByteArray();
    }

    QByteArray bytes;
    if (solidRar) {
        SolidRar reader(path);
        auto *book = reader.book.get();
        if (!book || !ar_parse_entry_at(book, index) || reader.name() != name
            || ar_entry_get_size(book) != size_t(size))
            return {};
        while (bytes.size() < size) {
            const auto start = bytes.size();
            const auto count = qMin<qint64>(blockSize, size - start);
            bytes.resize(start + count);
            if (!ar_entry_uncompress(book, bytes.data() + start, count))
                return {};
        }
        return bytes;
    }
    auto reader = openArchive(parts);
    auto *a = reader.get();
    if (!a)
        return {};
    archive_entry *header = nullptr;
    for (qint64 i = 0; i <= index; ++i) {
        const int status = archive_read_next_header(a, &header);
        if ((status != ARCHIVE_OK && status != ARCHIVE_WARN) || !header)
            return {};
    }
    if (entryName(header) != name || archive_entry_is_encrypted(header) || archive_entry_size(header) != size)
        return {};
    if (archive_format(a) == ARCHIVE_FORMAT_ZIP && QByteArray(archive_format_name(a)).contains("deflation-64-bit"))
        return readDeflate64(path, archive_filter_bytes(a, 0), size);

    QBuffer output(&bytes);
    if (!output.open(QIODevice::WriteOnly) || !readPage(a, output, size))
        return {};
    return bytes;
}
