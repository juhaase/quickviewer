#include <QApplicationStatic>
#include <QBuffer>
#include <QColorSpace>
#include <QImageIOPlugin>
#include <QImageReader>
#include <QThread>
#include <QVariant>
#include <QtEndian>

#include <libheif/heif.h>
#include <libheif/heif_sequences.h>
#include <memory>

namespace {

// Qt can unload image plugins during CRT shutdown, after libheif's globals
// have been destroyed. Release the codecs while the application still exists.
struct HeifLibrary
{
    const bool ready = heif_init(nullptr).code == heif_error_Ok;
    ~HeifLibrary() { if (ready) heif_deinit(); }
};

Q_APPLICATION_STATIC(HeifLibrary, library)

QByteArray detectFormat(QIODevice *device)
{
    if (!device || !device->isReadable())
        return {};
    const auto prefix = device->peek(128);
    const QByteArrayView mime(heif_get_file_mime_type(
        reinterpret_cast<const uint8_t *>(prefix.constData()), int(prefix.size())));
    if (mime == "image/heic" || mime == "image/heic-sequence")
        return "heic";
    if (mime == "image/heif" || mime == "image/heif-sequence")
        return "heif";
    if (mime == "image/avif" || mime == "image/avif-sequence")
        return "avif";
    return {};
}

// Let libheif skip compressed data on disk when Qt only needs the size.
const heif_reader fileReader = {
    1,
    [](void *p) -> int64_t { return static_cast<QIODevice *>(p)->pos(); },
    [](void *data, size_t size, void *p) -> int {
        return size > INT64_MAX || static_cast<QIODevice *>(p)->read(
                   static_cast<char *>(data), qint64(size)) != qint64(size);
    },
    [](int64_t pos, void *p) -> int { return !static_cast<QIODevice *>(p)->seek(pos); },
    [](int64_t size, void *p) {
        return size <= static_cast<QIODevice *>(p)->size()
            ? heif_reader_grow_status_size_reached : heif_reader_grow_status_size_beyond_eof;
    }
};

class HeifHandler final : public QImageIOHandler
{
public:
    bool canRead() const override
    {
        if (finished)
            return false;
        if (frameNumber < 0)
            return context ? !size.isEmpty() : !detectFormat(device()).isEmpty();
        // libheif reports the end of a sequence only on the next decode.
        return decodeFrame();
    }

    bool supportsOption(ImageOption option) const override
    {
        if (option != Animation)
            return option == Size || option == ImageFormat;
        // QMovie queries plugin capabilities without providing an image.
        if (!context && (!device() || !device()->isReadable() || device()->atEnd()))
            return true;
        return readHeader() && track;
    }

    QVariant option(ImageOption option) const override
    {
        if (!readHeader())
            return {};
        switch (option) {
        case Size: return size;
        case ImageFormat: return pixelFormat;
        case Animation: return bool(track);
        default: return {};
        }
    }

    int currentImageNumber() const override { return frameNumber; }
    int nextImageDelay() const override { return delay; }
    int imageCount() const override
    {
        if (!readHeader())
            return 0;
        return !track ? 1 : (finished ? frameNumber + 1 : 0);
    }
    int loopCount() const override
    {
        if (!readHeader() || !track)
            return 0;
        const auto count = heif_track_get_number_of_repetitions(track.get());
        if (count == heif_sequence_track_number_of_repetitions_infinite)
            return -1;
        return qMax(0, int(qMin(count, uint32_t(INT_MAX))) - 1);
    }

    bool read(QImage *image) override;

private:
    bool readContainer(heif_context *ctx) const;
    bool readHeader() const;
    bool decodeFrame() const;

    // The compressed storage must outlive the context and its handles.
    mutable QByteArray input;
    mutable std::unique_ptr<heif_context, decltype(&heif_context_free)> context{nullptr, heif_context_free};
    mutable std::unique_ptr<heif_image_handle, decltype(&heif_image_handle_release)> primary{nullptr, heif_image_handle_release};
    mutable std::unique_ptr<heif_track, decltype(&heif_track_release)> track{nullptr, heif_track_release};
    mutable std::unique_ptr<heif_image, decltype(&heif_image_release)> frame{nullptr, heif_image_release};
    mutable QSize size;
    mutable QImage::Format pixelFormat = QImage::Format_Invalid;
    mutable bool finished = false;
    int frameNumber = -1;
    int delay = 0;
};

bool HeifHandler::readContainer(heif_context *ctx) const
{
    const auto readMemory = [&] {
        return heif_context_read_from_memory_without_copy(ctx, input.constData(), input.size(), nullptr);
    };
    heif_error result;
    auto *buffer = qobject_cast<QBuffer *>(device());
    if (!buffer && !device()->isSequential() && device()->pos() == 0) {
        result = heif_context_read_from_reader(ctx, &fileReader, device(), nullptr);
    } else {
        // Share QuickViewer's page buffer, including pages from archives.
        if (buffer && buffer->pos() == 0) {
            input = buffer->data();
            buffer->seek(input.size());
        } else {
            input = device()->readAll();
        }
        result = readMemory();
    }
    if (result.code == heif_error_Ok)
        return true;

    // Some early AVIF sequences have an incomplete still-image meta box.
    // Only on a missing primary item, let libheif read the movie by marking
    // that box as padding in a private copy. All media offsets stay intact.
    if (result.subcode != heif_suberror_No_pitm_box)
        return false;
    if (input.isEmpty() && device()->seek(0))
        input = device()->readAll();
    const QByteArrayView data(input);
    if (data.size() < 24 || data.sliced(4, 8) != "ftypavis")
        return false;
    const qint64 offset = qFromBigEndian<quint32>(data.data());
    if (offset < 16 || offset > data.size() - 8 || data.sliced(offset + 4, 4) != "meta")
        return false;
    input.replace(offset + 4, 4, "free");
    return readMemory().code == heif_error_Ok && heif_context_has_sequence(ctx);
}

bool HeifHandler::readHeader() const
{
    if (context)
        return !size.isEmpty();
    if (detectFormat(device()).isEmpty())
        return false;
    context.reset(heif_context_alloc());
    auto *ctx = context.get();
    if (!ctx)
        return false;

    // Enforce Qt's output allocation limit before libheif allocates pixels.
    const int limit = QImageReader::allocationLimit();
    if (limit > 0) {
        auto &pixels = heif_context_get_security_limits(ctx)->max_image_size_pixels;
        const uint64_t maxPixels = uint64_t(limit) * 1024 * 1024 / 4;
        if (!pixels || maxPixels < pixels)
            pixels = maxPixels;
    }

    if (!readContainer(ctx))
        return false;
    if (heif_context_has_sequence(ctx)) {
        track.reset(heif_context_get_track(ctx, 0));
        if (track && heif_track_get_track_handler_type(track.get()) != heif_track_type_image_sequence)
            track.reset();
    }
    bool alpha;
    if (track) {
        uint16_t w = 0, h = 0;
        if (heif_track_get_image_resolution(track.get(), &w, &h).code != heif_error_Ok
            || !heif_track_get_timescale(track.get()))
            return false;
        size = QSize(w, h);
        alpha = heif_track_has_alpha_channel(track.get());
    } else {
        heif_image_handle *handle = nullptr;
        if (heif_context_get_primary_image_handle(ctx, &handle).code != heif_error_Ok)
            return false;
        primary.reset(handle);
        size = QSize(heif_image_handle_get_width(handle), heif_image_handle_get_height(handle));
        alpha = heif_image_handle_has_alpha_channel(handle);
    }
    pixelFormat = alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32;
    return !size.isEmpty();
}

bool HeifHandler::decodeFrame() const
{
    if (finished)
        return false;
    if (frame)
        return true;

    std::unique_ptr<heif_decoding_options, decltype(&heif_decoding_options_free)>
        options(heif_decoding_options_alloc(), heif_decoding_options_free);
    if (!options)
        return false;
    options->convert_hdr_to_8bit = 1;
    options->ignore_sequence_editlist = 1; // QMovie handles repetitions.

    // QuickViewer already decodes several pages concurrently. Use parallel
    // tiles or parallel codec workers, without multiplying the two pools.
    const int workers = qBound(1, QThread::idealThreadCount() / 4, 8);
    heif_image_tiling tiles{};
    const bool grid = primary && heif_image_handle_get_image_tiling(primary.get(), 0, &tiles).code == heif_error_Ok
        && (tiles.num_columns > 1 || tiles.num_rows > 1);
    heif_context_set_max_decoding_threads(context.get(), grid && workers > 1 ? workers : 0);
    options->num_codec_threads = grid ? 1 : workers;

    heif_image *decoded = nullptr;
    const auto result = track
        ? heif_track_decode_next_image(track.get(), &decoded, heif_colorspace_RGB,
                                       heif_chroma_interleaved_RGBA, options.get())
        : heif_decode_image(primary.get(), &decoded, heif_colorspace_RGB,
                            heif_chroma_interleaved_RGBA, options.get());
    frame.reset(decoded);
    if (result.code != heif_error_Ok || !frame
        || heif_image_get_primary_width(decoded) != size.width()
        || heif_image_get_primary_height(decoded) != size.height()) {
        finished = true;
        return false;
    }
    return true;
}

bool HeifHandler::read(QImage *image)
{
    if (!readHeader() || !decodeFrame())
        return false;
    size_t stride = 0;
    const auto *pixels = heif_image_get_plane_readonly2(frame.get(), heif_channel_interleaved, &stride);
    if (!pixels || stride < size_t(size.width()) * 4)
        return false;
    const auto format = heif_image_is_premultiplied_alpha(frame.get())
        ? QImage::Format_RGBA8888_Premultiplied : QImage::Format_RGBA8888;
    QImage view(pixels, size.width(), size.height(), qsizetype(stride), format);
    QImage result = view.convertToFormat(pixelFormat);
    if (result.isNull())
        return false;
    const auto profileSize = heif_image_get_raw_color_profile_size(frame.get());
    if (profileSize) {
        QByteArray profile(qsizetype(profileSize), Qt::Uninitialized);
        if (heif_image_get_raw_color_profile(frame.get(), profile.data()).code == heif_error_Ok) {
            result.setColorSpace(QColorSpace::fromIccProfile(profile));
            if (result.colorSpace().isValid())
                result.convertToColorSpace(QColorSpace::SRgb);
        }
    }
    result.setColorSpace(QColorSpace::SRgb);
    if (track) {
        const double ms = 1000.0 * heif_image_get_duration(frame.get()) / heif_track_get_timescale(track.get());
        delay = qRound(qMin(ms, double(INT_MAX)));
    } else {
        finished = true;
    }
    frame.reset();
    ++frameNumber;
    *image = std::move(result);
    return true;
}

} // namespace

class HeifPlugin final : public QImageIOPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QImageIOHandlerFactoryInterface_iid FILE "heif.json")
public:
    Capabilities capabilities(QIODevice *device, const QByteArray &format) const override
    {
        if (!library->ready)
            return {};
        const auto key = format.isEmpty() ? detectFormat(device) : format;
        if ((key == "heic" || key == "heif") && heif_have_decoder_for_format(heif_compression_HEVC))
            return CanRead;
        if (key == "avif" && heif_have_decoder_for_format(heif_compression_AV1))
            return CanRead;
        return {};
    }

    QImageIOHandler *create(QIODevice *device, const QByteArray &format) const override
    {
        auto *handler = new HeifHandler;
        handler->setDevice(device);
        handler->setFormat(format.isEmpty() ? detectFormat(device) : format);
        return handler;
    }
};

#include "qheif.moc"
