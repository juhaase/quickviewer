#include "printresolution.h"
#include <QApplicationStatic>
#include <QBuffer>
#include <QColorSpace>
#include <QImageIOPlugin>
#include <QSemaphore>
#include <QThread>
#include <QThreadPool>
#include <QVariant>
#include <QtEndian>

#include <atomic>
#include <jxl/cms.h>
#include <jxl/decode_cxx.h>
#include <jxl/encode.h>

namespace {

// QuickViewer prefetches pages on Qt's global pool. Use a separate shared
// pool for libjxl so it can always make progress while pages wait for pixels.
class DecodePool : public QThreadPool
{
public:
    DecodePool()
    {
        // Leave capacity for the calling threads, resizing and the UI.
        setMaxThreadCount(qBound(1, QThread::idealThreadCount() * 3 / 4, 24));
    }
};

Q_APPLICATION_STATIC(DecodePool, decodePool)

JxlParallelRetCode runParallel(void *, void *data, JxlParallelRunInit init,
                               JxlParallelRunFunction task, uint32_t first, uint32_t end)
{
    auto &pool = *decodePool;
    const int count = int(qMin(uint32_t(pool.maxThreadCount()), end - first));
    if (const auto status = init(data, qMax(1, count)))
        return status;

    // libjxl requires a distinct scratch-space ID per concurrent worker.
    std::atomic<uint64_t> next{first};
    QSemaphore done;
    auto run = [&](int id) {
        for (;;) {
            auto i = next.fetch_add(1, std::memory_order_relaxed);
            if (i >= end)
                return;
            task(data, uint32_t(i), id);
        }
    };
    // Queue helpers even when the pool is busy. They can join a long decode
    // as soon as another page finishes. Worker 0 always runs on the caller.
    int started = 0;
    for (int id = 1; id < count && next.load(std::memory_order_relaxed) < end; ++id) {
        pool.start([&, id] { run(id); done.release(); });
        ++started;
    }
    run(0);
    done.acquire(started);
    return JXL_PARALLEL_RET_SUCCESS;
}

bool hasSignature(QIODevice *device)
{
    if (!device || !device->isReadable())
        return false;
    const QByteArray prefix = device->peek(12);
    const auto signature = JxlSignatureCheck(
        reinterpret_cast<const uint8_t *>(prefix.constData()), prefix.size());
    return signature == JXL_SIG_CODESTREAM || signature == JXL_SIG_CONTAINER;
}

QSize exifDotsPerMeter(QByteArrayView box)
{
    // The JXL offset is relative to the end of the offset field.
    if (box.size() < 4)
        return {};
    const auto offset = qFromBigEndian<quint32>(box.data());
    if (offset > box.size() - 4)
        return {};
    const auto dpm = PrintResolution::fromTiff(box.sliced(4 + qsizetype(offset))) / 0.0254;
    if (dpm.isEmpty() || dpm.width() > INT_MAX || dpm.height() > INT_MAX)
        return {};
    return dpm.toSize();
}

// Scan only container boxes, without decoding frames. Keep optional metadata
// separate so a corrupt Brotli stream cannot abort the image decoder.
QSize printDotsPerMeter(QByteArrayView input)
{
    auto dec = JxlDecoderMake(nullptr);
    if (!dec || JxlDecoderSubscribeEvents(dec.get(), JXL_DEC_BOX) != JXL_DEC_SUCCESS
        || JxlDecoderSetDecompressBoxes(dec.get(), JXL_TRUE) != JXL_DEC_SUCCESS
        || JxlDecoderSetInput(dec.get(), reinterpret_cast<const uint8_t *>(input.data()), input.size())
            != JXL_DEC_SUCCESS)
        return {};
    JxlDecoderCloseInput(dec.get());
    while (JxlDecoderProcessInput(dec.get()) == JXL_DEC_BOX) {
        JxlBoxType type;
        if (JxlDecoderGetBoxType(dec.get(), type, JXL_TRUE) != JXL_DEC_SUCCESS
            || QByteArrayView(type, 4) != "Exif")
            continue;

        // Bound decompression. The primary TIFF directory normally fits in
        // the first 64 KiB, even when a large thumbnail follows it.
        QByteArray exif(64 * 1024, Qt::Uninitialized);
        if (JxlDecoderSetBoxBuffer(dec.get(), reinterpret_cast<uint8_t *>(exif.data()), exif.size())
            != JXL_DEC_SUCCESS)
            return {};
        const auto status = JxlDecoderProcessInput(dec.get());
        const auto used = exif.size() - JxlDecoderReleaseBoxBuffer(dec.get());
        if (status == JXL_DEC_BOX || status == JXL_DEC_SUCCESS || status == JXL_DEC_BOX_NEED_MORE_OUTPUT)
            return exifDotsPerMeter(QByteArrayView(exif).first(used));
        break;
    }
    return {};
}

class JxlHandler final : public QImageIOHandler
{
public:
    bool canRead() const override
    {
        return !finished && (decoder || hasSignature(device()));
    }

    bool supportsOption(ImageOption option) const override
    {
        if (option != Animation)
            return option == Size || option == ImageFormat;
        // QMovie asks about the format with an empty device. For real pages
        // QuickViewer needs to distinguish stills from animations.
        if (!decoder && !finished && (!device() || !device()->isReadable() || device()->atEnd()))
            return true;
        return readHeader() && info.have_animation;
    }

    QVariant option(ImageOption option) const override
    {
        if (!readHeader())
            return {};
        switch (option) {
        case Size: return size();
        case ImageFormat: return formatForDisplay();
        case Animation: return bool(info.have_animation);
        default: return {};
        }
    }

    int currentImageNumber() const override { return frameNumber; }
    int nextImageDelay() const override { return delay; }
    int imageCount() const override
    {
        if (!readHeader())
            return 0;
        // Counting animation frames up front would require scanning the file.
        return !info.have_animation ? 1 : (finished ? frameNumber + 1 : 0);
    }

    int loopCount() const override
    {
        if (!readHeader() || !info.have_animation)
            return 0;
        return int(qMin(info.animation.num_loops, uint32_t(INT_MAX))) - 1;
    }

    bool read(QImage *image) override;

private:
    bool readHeader() const;
    bool setInput(JxlDecoder *dec) const;
    JxlDecoderStatus nextEvent(JxlDecoder *dec) const;
    QSize size() const { return QSize(int(info.xsize), int(info.ysize)); }
    QImage::Format formatForDisplay() const
    {
        return info.alpha_bits ? QImage::Format_ARGB32 : QImage::Format_RGB32;
    }

    // The compressed bytes must outlive the decoder, including between frames.
    mutable QByteArray input;
    mutable JxlDecoderPtr decoder;
    mutable JxlBasicInfo info{};
    QSize printDpm;
    bool finished = false;
    int frameNumber = -1;
    int delay = 0;
};

bool JxlHandler::setInput(JxlDecoder *dec) const
{
    const auto *bytes = reinterpret_cast<const uint8_t *>(input.constData());
    if (JxlDecoderSetInput(dec, bytes, input.size()) != JXL_DEC_SUCCESS)
        return false;
    if (device()->atEnd())
        JxlDecoderCloseInput(dec);
    return true;
}

JxlDecoderStatus JxlHandler::nextEvent(JxlDecoder *dec) const
{
    for (;;) {
        const auto status = JxlDecoderProcessInput(dec);
        if (status != JXL_DEC_NEED_MORE_INPUT || device()->atEnd())
            return status;

        const auto remaining = JxlDecoderReleaseInput(dec);
        const auto chunk = device()->read(1024 * 1024);
        if (chunk.isEmpty())
            return JXL_DEC_ERROR;
        input = remaining ? input.right(remaining) + chunk : chunk;
        if (!setInput(dec))
            return JXL_DEC_ERROR;
    }
}

bool JxlHandler::readHeader() const
{
    if (decoder || finished)
        return true;
    if (!hasSignature(device()))
        return false;

    // QuickViewer already holds the compressed page in memory. Share that
    // QByteArray instead of copying it again for every prefetched page.
    auto *buffer = qobject_cast<QBuffer *>(device());
    if (buffer && buffer->pos() == 0) {
        input = buffer->data();
        buffer->seek(input.size());
    } else {
        // A catalog size query normally needs just the first few bytes.
        input = device()->read(4096);
    }

    auto dec = JxlDecoderMake(nullptr);
    constexpr int events = JXL_DEC_BASIC_INFO | JXL_DEC_COLOR_ENCODING
                         | JXL_DEC_FRAME | JXL_DEC_FULL_IMAGE;
    if (!dec
        || JxlDecoderSetParallelRunner(dec.get(), runParallel, nullptr) != JXL_DEC_SUCCESS
        || JxlDecoderSetCms(dec.get(), *JxlGetDefaultCms()) != JXL_DEC_SUCCESS
        || JxlDecoderSetUnpremultiplyAlpha(dec.get(), JXL_TRUE) != JXL_DEC_SUCCESS
        || JxlDecoderSubscribeEvents(dec.get(), events) != JXL_DEC_SUCCESS
        || !setInput(dec.get()))
        return false;
    if (nextEvent(dec.get()) != JXL_DEC_BASIC_INFO
        || JxlDecoderGetBasicInfo(dec.get(), &info) != JXL_DEC_SUCCESS
        || info.xsize > INT_MAX || info.ysize > INT_MAX)
        return false;
    decoder = std::move(dec);
    return true;
}

bool JxlHandler::read(QImage *image)
{
    if (finished || !readHeader())
        return false;
    finished = true;
    QImage pixels;
    const auto format = info.alpha_bits ? QImage::Format_RGBA8888 : QImage::Format_RGBX8888;
    if (!allocateImage(size(), format, &pixels))
        return false;
    if (frameNumber < 0 && info.have_container)
        printDpm = printDotsPerMeter(input);

    const JxlPixelFormat layout{4, JXL_TYPE_UINT8, JXL_NATIVE_ENDIAN, 0};
    JxlFrameHeader frame{};
    auto *dec = decoder.get();
    for (;;) {
        switch (nextEvent(dec)) {
        case JXL_DEC_COLOR_ENCODING: {
            // The viewer displays 8-bit RGB. Convert embedded profiles before
            // quantization, including grayscale and wide-gamut input.
            JxlColorEncoding srgb{};
            JxlColorEncodingSetToSRGB(&srgb, info.num_color_channels == 1);
            if (JxlDecoderSetOutputColorProfile(dec, &srgb, nullptr, 0) != JXL_DEC_SUCCESS)
                return false;
            break;
        }
        case JXL_DEC_FRAME:
            if (JxlDecoderGetFrameHeader(dec, &frame) != JXL_DEC_SUCCESS)
                return false;
            break;
        case JXL_DEC_NEED_IMAGE_OUT_BUFFER:
            if (JxlDecoderSetImageOutBuffer(dec, &layout, pixels.bits(), pixels.sizeInBytes())
                != JXL_DEC_SUCCESS)
                return false;
            break;
        case JXL_DEC_FULL_IMAGE:
            finished = frame.is_last;
            if (finished) {
                // Release libjxl's working buffers before the page is resized.
                decoder.reset();
                input.clear();
            }
            // In-place channel reorder to QuickViewer's packed pixel layout.
            pixels.convertTo(formatForDisplay());
            pixels.setColorSpace(QColorSpace::SRgb);
            if (!printDpm.isEmpty()) {
                pixels.setDotsPerMeterX(printDpm.width());
                pixels.setDotsPerMeterY(printDpm.height());
            }
            *image = std::move(pixels);
            if (info.have_animation) {
                const auto &a = info.animation;
                delay = qRound(qMin(1000.0 * frame.duration * a.tps_denominator / a.tps_numerator,
                                    double(INT_MAX)));
            }
            ++frameNumber;
            return true;
        default:
            return false;
        }
    }
}

} // namespace

class JxlPlugin final : public QImageIOPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QImageIOHandlerFactoryInterface_iid FILE "jxl.json")
public:
    Capabilities capabilities(QIODevice *device, const QByteArray &format) const override
    {
        if (format == "jxl" || (format.isEmpty() && hasSignature(device)))
            return CanRead;
        return {};
    }

    QImageIOHandler *create(QIODevice *device, const QByteArray &) const override
    {
        auto *handler = new JxlHandler;
        handler->setDevice(device);
        handler->setFormat("jxl");
        return handler;
    }
};

#include "qjxl.moc"
