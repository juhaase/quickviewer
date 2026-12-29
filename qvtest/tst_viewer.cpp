// Opt-in driver linked only into tst_viewer. Exercise the normal application
// entry point and keep all files beside a disposable copy of the test binary.
#include "imageformats.h"
#include <QDialogButtonBox>
#include <QFile>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QSlider>
#include <cmath>
#include <QTest>
#include <qt_windows.h>
#include <psapi.h>
#ifdef _DEBUG
#include <crtdbg.h>
#endif

#include "ResizeHalf.h"
#include "exif.h"
#include "qzimg.h"
#include "svgnative/SVGDocument.h"
#include "svgnative/ports/qt/QSVGRenderer.h"
#include <QProcess>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include "fileassocdialog.h"
#include "catalog/managedatabasedialog.h"
#include "brightnesswindow.h"
#include "catalog/catalogwindow.h"
#include "catalog/databasesettingdialog.h"
#include "folderwindow.h"
#include "fileloaderdirectory.h"
#include "optionsdialog.h"
#include "pageslider.h"
#include "renamedialog.h"
#include "volumemanager.h"
#include "volumemanagerbuilder.h"
#include "fileloaderarchive.h"
#include "mainwindow.h"
#include "qvapplication.h"
#include "thumbnailmanager.h"
#include "models/catalog/catalogtitle.h"
#include "models/catalog/volumescan.h"
#include "viewermetrics.h"
#ifdef QV_WITH_LUMINOR
#include "qluminor.h"
#endif

namespace {
VolumeOptions volumeOptions()
{
    return VolumeOptions(qApp->profile());
}

QString root()
{
    return QCoreApplication::applicationDirPath();
}

QString page(int index)
{
    return root() + QStringLiteral("/fixtures/pages/%1.png").arg(index, 2, 10, QChar('0'));
}

QColor pageColor(int index)
{
    if (index == -1)
        return Qt::magenta;  // Launcher image, distinct from every navigation page.
    return QColor(32 + index * 9, 176 - index * 5, 64 + (index * 17) % 147);
}

bool writeBytes(const QString &name, const QByteArray &data)
{
    QFile file(name);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

// Four different corners make reflections and 180 degree rotations observable.
QByteArray taggedJpeg(int orientation, bool dimensions = true)
{
    QImage image(96, 64, QImage::Format_RGB32);
    QPainter painter(&image);
    for (int i = 0; i < 4; ++i) {
        const QColor colors[] = {Qt::red, Qt::green, Qt::blue, Qt::yellow};
        painter.fillRect((i % 2) * 48, (i / 2) * 32, 48, 32, colors[i]);
    }
    painter.end();
    QBuffer jpeg;
    if (!jpeg.open(QIODevice::WriteOnly) || !image.save(&jpeg, "jpg", 100))
        return {};

    QByteArray exif("Exif\0\0II", 8);
    QDataStream out(&exif, QIODevice::Append);
    out.setByteOrder(QDataStream::LittleEndian);
    auto entry = [&](quint16 tag, quint16 type, quint32 value) {
        out << tag << type << quint32(1) << value;
    };
    constexpr int subIfd = 8 + 2 + 3 * 12 + 4;
    const quint16 fields = dimensions ? 6 : 4;
    const int rationals = subIfd + 2 + fields * 12 + 4;
    out << quint16(42) << quint32(8) << quint16(3);
    entry(0x102, 3, 8);
    entry(0x112, 3, orientation);
    entry(0x8769, 4, subIfd);
    out << quint32(0) << fields;
    entry(0x9201, 10, rationals);
    entry(0x9204, 10, rationals + 8);
    entry(0x9206, 5, rationals + 16);
    if (dimensions) {
        entry(0xa002, 4, image.width());
        entry(0xa003, 4, image.height());
    }
    entry(0xa405, 3, 50);
    out << quint32(0) << qint32(7) << qint32(1) << qint32(-1) << qint32(3) << quint32(5) << quint32(2);
    QByteArray segment;
    QDataStream header(&segment, QIODevice::WriteOnly);
    header << quint16(0xffe1) << quint16(exif.size() + 2);
    auto bytes = jpeg.data();
    bytes.insert(2, segment + exif);
    return bytes;
}

quint64 ticks(FILETIME value)
{
    return (quint64(value.dwHighDateTime) << 32) | value.dwLowDateTime;
}

QJsonObject processSample()
{
    const HANDLE process = GetCurrentProcess();
    FILETIME creation, exit, kernel, user, now;
    PROCESS_MEMORY_COUNTERS memory{};
    DWORD handles;
    if (!GetProcessTimes(process, &creation, &exit, &kernel, &user)
        || !GetProcessMemoryInfo(process, &memory, sizeof(memory))
        || !GetProcessHandleCount(process, &handles))
        qFatal("Unable to sample viewer process");
    GetSystemTimePreciseAsFileTime(&now);
    return {{"elapsedMs", (ticks(now) - ticks(creation)) / 10000.0},
            {"cpuMs", (ticks(kernel) + ticks(user)) / 10000.0},
            {"workingSetBytes", qint64(memory.WorkingSetSize)},
            {"peakBytes", qint64(memory.PeakWorkingSetSize)},
            {"handles", int(handles)}};
}
}

// Capture the very first show, before a queued resize could mask a stale
// restored geometry. Only enabled in the disposable relaunch processes.
class FirstShowObserver : public QObject
{
public:
    using QObject::QObject;

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::Show) {
            if (auto *main = qobject_cast<MainWindow *>(object); main && !main->property("firstSize").isValid()) {
                main->setProperty("firstSize", main->size());
                main->setProperty("firstMaximized", main->isMaximized());
            }
        }
        return false;
    }
};

class ViewerTest : public QObject
{
    Q_OBJECT

    MainWindow *window = nullptr;
    ImageView *view = nullptr;
    int paints = 0;
    Q_INVOKABLE void captureVersionUrl(QUrl url) { setProperty("versionUrl", url); }
    int interimFrames = 0;
    const bool functionalOnly = qEnvironmentVariableIntValue("QV_FUNCTIONAL_ONLY");
    QJsonObject measurements;
    QTemporaryDir liveFolders; // Keep watched folders until the viewer closes.

    QAction *action(const char *id) const
    {
        auto *item = window->findChild<QAction *>(id);
        if (!item)
            qFatal("Missing action %s", id);
        return item;
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Paint && watched == view->viewport())
            ++paints;
        return false;
    }

    QColor center() const
    {
        QWidget *viewport = view->viewport();
        const QRect sample(viewport->rect().center(), QSize(1, 1));
        return viewport->grab(sample).toImage().pixelColor(0, 0);
    }

    // Only finish once the event loop has processed a real paint and the
    // displayed page agrees with the expected color. Grabbing alone can
    // force a synchronous repaint of a frame the viewer hasn't shown yet.
    double waitForPage(int index, int before, QElapsedTimer &clock)
    {
        while (clock.elapsed() < 5000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            if (paints > before) {
                const double ms = clock.nsecsElapsed() / 1e6;
                if (center() == pageColor(index))
                    return ms;
                ++interimFrames;
                before = paints;
            }
            QThread::usleep(250);
        }
        window->grab().save("unexpected-page.png");
        qWarning() << "Expected page" << index << pageColor(index) << "got" << center()
                   << window->windowTitle() << "viewport" << view->viewport()->size()
                   << "scene" << view->sceneRect() << "items" << view->scene()->items().size();
        for (auto *item : view->scene()->items())
            qWarning() << item->isVisible() << item->sceneBoundingRect();
        return -1;
    }

    void verifyFileHandoff()
    {
        QVERIFY(qApp->profile().ui.singleInstance);
        QVERIFY(qEnvironmentVariable("USERNAME").startsWith("QV-verify-"));
        const auto forwarded = root() + QStringLiteral("/fixtures/\u6b21\u306e\u30da\u30fc\u30b8 07.png");
        QVERIFY(QFile::copy(page(7), forwarded));
        const auto relative = root() + QStringLiteral("/fixtures/relative/名前 08.png");
        QVERIFY(QDir().mkpath(QFileInfo(relative).absolutePath()));
        QVERIFY(QFile::copy(page(8), relative));
        for (const bool fromOtherFolder : {false, true}) {
            const QFileInfo target(fromOtherFolder ? relative : forwarded);
            QProcess fileClient, activationClient;
            fileClient.setArguments({fromOtherFolder ? target.fileName() : QDir::toNativeSeparators(forwarded)});
            QList<QProcess *> launches{&fileClient};
            // Overlap the relative request with a second launch that only raises the window.
            if (fromOtherFolder)
                launches.append(&activationClient);
            const int before = paints;
            for (auto *client : launches) {
                client->setProgram(root() + "/QuickViewer.exe");
                client->setWorkingDirectory(fromOtherFolder ? target.absolutePath() : root());
                client->start();
                QVERIFY2(client->waitForStarted(5000), qPrintable(client->errorString()));
            }
            // Let the receiver process both launches on its event loop.
            QDeadlineTimer deadline(10000);
            for (auto *client : launches) {
                while (client->state() != QProcess::NotRunning && !deadline.hasExpired())
                    QTest::qWait(10);
                if (client->state() != QProcess::NotRunning) {
                    client->kill();
                    client->waitForFinished(5000);
                    QFAIL(qPrintable("A second viewer remained open for " + target.fileName()
                                     + ": " + QString::fromLocal8Bit(client->readAllStandardError())));
                }
                QCOMPARE(client->exitStatus(), QProcess::NormalExit);
                QCOMPARE(client->exitCode(), 0);
            }
            QElapsedTimer clock;
            clock.start();
            QVERIFY(waitForPage(fromOtherFolder ? 8 : 7, before, clock) >= 0);
            QVERIFY(window->windowTitle().contains(target.fileName()));
        }
    }

    // Wait for GUI delivery, since a finished worker can still have catalogCreated queued.
    static CatalogWatcher *indexCatalog(ThumbnailManager *manager, const CatalogRecord &request)
    {
        auto *job = manager->idleCatalogWatcher();
        if (!job)
            return nullptr;
        QSignalSpy finished(job, &QFutureWatcherBase::finished);
        if (!manager->createCatalogAsync({request}, volumeOptions()) || (finished.isEmpty() && !finished.wait(15000)))
            return nullptr;
        return job;
    }

private slots:
    void init()
    {
        if (functionalOnly) {
            static const QList<QByteArray> workloads{"decode", "linkedFolders", "memoryDiagnostics"};
            if (workloads.contains(QTest::currentTestFunction()))
                QSKIP("Timed workload requires -ViewerRuns");
        }
        QTest::failOnWarning(QRegularExpression(
            "QObject::connect: No such (signal|slot)|QMetaObject::connectSlotsByName: No matching signal"
            "|QFutureWatcher::connect: connecting after calling setFuture"));
    }

    void initTestCase()
    {
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *main = qobject_cast<MainWindow *>(widget))
                window = main;
        }
        QVERIFY(window);
        view = window->findChild<ImageView *>();
        QVERIFY(view);
        if (qEnvironmentVariableIsSet("QV_TEST_RESTART"))
            return;
        QVERIFY(QFileInfo::exists(root() + "/database/thumbnail.sqlite3.db"));
        QCOMPARE(QFileInfo(qApp->catalogDatabasePath()).absolutePath(), root() + "/database");
        view->viewport()->installEventFilter(this);
        if (qApp->arguments().size() > 1) {
            QElapsedTimer clock;
            clock.start();
            QVERIFY(waitForPage(-1, -1, clock) >= 0);
            measurements["startup"] = processSample();
        }
        window->resize(1024, 740);
        QTRY_VERIFY(window->isVisible());
        if (action("actionShowFolder")->isChecked())
            action("actionShowFolder")->trigger();
        qApp->profile().window.titleFormat = "%p";
        QJsonObject shortcuts;
        for (auto *item : window->findChildren<QAction *>()) {
            if (item->objectName().isEmpty())
                continue;
            QJsonArray keys;
            for (const auto &key : item->shortcuts())
                keys.append(key.toString(QKeySequence::PortableText));
            shortcuts[item->objectName()] = keys;
        }
        QVERIFY(!shortcuts.isEmpty());
        QVERIFY(writeBytes("shortcuts.json", QJsonDocument(shortcuts).toJson()));
    }

    void fixtures()
    {
        QVERIFY(QDir().mkpath("fixtures/pages"));
        QVERIFY(QDir().mkpath("fixtures/formats"));
        for (int i = 0; i < 20; ++i) {
            QImage image(600, 900, QImage::Format_RGB32);
            image.fill(pageColor(i));
            QPainter painter(&image);
            painter.fillRect(0, 0, 100 + 10 * i, 65, Qt::white);
            painter.end();
            QVERIFY(image.save(page(i)));
        }

        QImage image(320, 480, QImage::Format_RGB32);
        image.fill(QColor(48, 96, 144));
        image.setColorSpace(QColorSpace::SRgb);
        for (const auto &ext : {"jpg", "bmp", "png", "webp", "tiff"}) {
            const QString name = QStringLiteral("fixtures/formats/絵-") + ext + "." + ext;
            QVERIFY2(image.save(name), qPrintable(name));
            const QImage decoded(name);
            QCOMPARE(decoded.size(), image.size());
            const QColor pixel = decoded.pixelColor(10, 10);
            QVERIFY(qAbs(pixel.red() - 48) <= 3 && qAbs(pixel.green() - 96) <= 3
                    && qAbs(pixel.blue() - 144) <= 3);
            if (QString::fromLatin1(ext) == "png")
                QCOMPARE(decoded.colorSpace(), image.colorSpace());
        }

        QBuffer jpeg;
        QVERIFY(jpeg.open(QIODevice::WriteOnly));
        QVERIFY(image.save(&jpeg, "jpg"));
        // APP1, little-endian TIFF. Orientation 6 and an Exif sub-IFD
        // containing PixelXDimension and PixelYDimension (320 x 480).
        auto exif = jpeg.data();
        exif.insert(2, QByteArray::fromHex(
            "ffe1004c45786966000049492a00080000000200"
            "12010300010000000600000069870400010000002600000000000000"
            "020002a00400010000004001000003a0040001000000e001000000000000"));
        QVERIFY(writeBytes("fixtures/formats/oriented.jpg", exif));
        QImageReader reader("fixtures/formats/oriented.jpg");
        reader.setAutoTransform(true);
        QCOMPARE(reader.read().size(), QSize(480, 320));
        QVERIFY(writeBytes("fixtures/incomplete.jpg", exif.left(13)));
        QVERIFY(QImage("fixtures/incomplete.jpg").isNull());

        image = QImage(4096, 3072, QImage::Format_ARGB32);
        image.fill(qRgba(31, 98, 220, 127));
        QVERIFY(image.save("fixtures/formats/large.png"));
        const QImage decoded("fixtures/formats/large.png");
        QCOMPARE(decoded.size(), image.size());
        QCOMPARE(decoded.pixel(800, 900), image.pixel(800, 900));
        QVERIFY(writeBytes("fixtures/formats/vector.svg",
                           "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"64\" height=\"32\">"
                           "<rect width=\"64\" height=\"32\" fill=\"red\"/></svg>"));
        QCOMPARE(QImage("fixtures/formats/vector.svg").size(), QSize(64, 32));
    }

    void metadataFields()
    {
        // Orientation 6 and a flash with compulsory firing and detected return.
        const auto data = QByteArray::fromHex(
            "45786966000049492a00080000000200120103000100000006000000"
            "69870400010000002600000000000000010009920300010000000f00000000000000");
        easyexif::EXIFInfo info;
        QCOMPARE(info.parseFromEXIFSegment(reinterpret_cast<const uchar *>(data.constData()), data.size()),
                 PARSE_EXIF_SUCCESS);
        QCOMPARE(info.Orientation, 6);
        QCOMPARE(int(info.Flash), 1);
        QCOMPARE(info.FlashReturnedLight, 3);
        QCOMPARE(info.FlashMode, 1);
    }

    void nativeSvg()
    {
        QFile file("fixtures/formats/vector.svg");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto data = file.readAll();
        const auto renderer = std::make_shared<SVGNative::QSVGRenderer>();
        const auto document = SVGNative::SVGDocument::CreateSVGDocument(data.constData(), renderer);
        QVERIFY(document);
        QImage canvas(64, 32, QImage::Format_ARGB32);
        canvas.fill(Qt::transparent);
        QPainter painter(&canvas);
        renderer->SetPainter(&painter);
        document->Render();
        painter.end();
        QCOMPARE(canvas.pixelColor(32, 16), QColor(Qt::red));
    }

    void resizing()
    {
        QJsonObject hashes;
        for (auto format : {QImage::Format_RGB32, QImage::Format_ARGB32}) {
            QImage source(128, 64, format);
            source.fill(QColor(192, 96, 48, 128));
            QPainter painter(&source);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.fillRect(61, 0, 67, 64, QColor(32, 32, 144, 128));
            painter.end();
            const auto check = [&](const QString &key, const QImage &image) {
                QCOMPARE(image.size(), QSize(64, 32));
                const auto pixel = image.pixelColor(10, 10);
                QVERIFY(qAbs(pixel.red() - 192) <= 1);
                QVERIFY(qAbs(pixel.green() - 96) <= 1);
                QVERIFY(qAbs(pixel.blue() - 48) <= 1);
                QCOMPARE(pixel.alpha(), source.pixelColor(20, 20).alpha());
                if (key == QString::number(QZimg::ResizeBicubic)) {
                    // Overshoot at the edge distinguishes the historical bicubic kernel.
                    QVERIFY(qAbs(image.pixelColor(29, 10).red() - 195) <= 1);
                }
                const auto bytes = image.convertToFormat(QImage::Format_RGBA8888);
                const QByteArrayView data(reinterpret_cast<const char *>(bytes.constBits()), bytes.sizeInBytes());
                hashes[QString::number(format) + "/" + key] =
                    QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
            };
            QImage half(64, 32, format);
            ResizeHalf resizer(ResizeHalf::RGBA8888);
            resizer.resizeHV(half.bits(), source.constBits(), source.width(), source.height(),
                             half.bytesPerLine(), source.bytesPerLine());
            check("half", half);
            for (auto filter : {QZimg::ResizeBicubic, QZimg::ResizeSpline16, QZimg::ResizeSpline36,
                                QZimg::ResizeLanczos3, QZimg::ResizeLanczos4})
                check(QString::number(filter), QZimg::scaled(source, half.size(), Qt::IgnoreAspectRatio, filter));
        }
        measurements["resizing"] = hashes;
    }

    void resizingAlpha()
    {
        // White must stay white even when the resampled alpha rounds down.
        QImage source(73, 35, QImage::Format_ARGB32);
        for (int y = 0; y < source.height(); ++y)
            for (int x = 0; x < source.width(); ++x)
                source.setPixel(x, y, qRgba(255, 255, 255, 64 + (x + 3 * y) % 32));

        for (auto filter : {QZimg::ResizeBicubic, QZimg::ResizeSpline16, QZimg::ResizeSpline36,
                            QZimg::ResizeLanczos3, QZimg::ResizeLanczos4}) {
            const auto image = QZimg::scaled(source, {31, 19}, Qt::IgnoreAspectRatio, filter);
            QCOMPARE(image.size(), QSize(31, 19));
            for (int y = 0; y < image.height(); ++y) {
                for (int x = 0; x < image.width(); ++x) {
                    const auto pixel = image.pixel(x, y);
                    QVERIFY(qAlpha(pixel) >= 48 && qAlpha(pixel) <= 112);
                    QVERIFY(qRed(pixel) >= 245 && qGreen(pixel) >= 245 && qBlue(pixel) >= 245);
                }
            }
        }
    }

    void independentPageDecoding()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QImage source(320, 160, QImage::Format_RGB32);
        source.fill(Qt::cyan);
        QVERIFY(source.save(directory.filePath("page.png")));

        ViewerProfile profile;
        profile.decode.textureLimit = 64;
        profile.decode.dontShrink = false;
        BookProgressManager progress(nullptr, directory.filePath("progress.ini"));
        PageManager pages(nullptr, profile, progress);
        QVERIFY(pages.loadVolume(directory.path()));
        const auto size = [&] { return pages.currentPageContent().first().pixels.size(); };
        QCOMPARE(size(), QSize(64, 32));
        const auto key = pages.currentPageContent().first().pixels.cacheKey();
        profile.shader.effect = qvEnums::NearestNeighbor;
        pages.reloadCurrentPage();
        QCOMPARE(pages.currentPageContent().first().pixels.cacheKey(), key);
        profile.decode.dontShrink = true;
        pages.reloadCurrentPage();
        QCOMPARE(size(), source.size());
    }

    void decoderSettingsInvalidatePixels()
    {
        const int limit = qApp->profile().decode.textureLimit;
        const bool original = qApp->profile().decode.dontShrink;
        const auto restore = qScopeGuard([&] {
            qApp->profile().decode.textureLimit = limit;
            qApp->profile().decode.dontShrink = original;
        });
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QImage source(320, 160, QImage::Format_RGB32);
        source.fill(Qt::cyan);
        QVERIFY(source.save(directory.filePath("page.png")));
        qApp->profile().decode.textureLimit = 64;
        qApp->profile().decode.dontShrink = false;
        VolumeManager volume(std::make_unique<FileLoaderDirectory>(nullptr, directory.path()), volumeOptions());
        volume.enumerate();
        const auto reduced = volume.getIndexedImageContent(0);
        QCOMPARE(reduced.pixels.size(), QSize(64, 32));
        QCOMPARE(volume.getIndexedImageContent(0).pixels.cacheKey(), reduced.pixels.cacheKey());
        qApp->profile().decode.dontShrink = true;
        // Changing UI state cannot mutate the snapshot held by a job.
        QCOMPARE(volume.getIndexedImageContent(0).pixels.cacheKey(), reduced.pixels.cacheKey());
        volume.setRendering(qApp->profile().decode, qApp->profile().shader.effect);
        QCOMPARE(volume.getIndexedImageContent(0).pixels.size(), source.size());
    }

    void readerFallback()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QImage original(24, 16, QImage::Format_RGB32);
        original.fill(Qt::cyan);
        QVERIFY(original.save(directory.filePath("renamed.jpg"), "PNG"));
        VolumeManager volume(std::make_unique<FileLoaderDirectory>(nullptr, directory.path()), volumeOptions());
        const auto result = volume.readImage("renamed.jpg");
        QCOMPARE(result.pixels, original);
    }

    void truncatedJpeg()
    {
        VolumeManager volume(std::make_unique<FileLoaderDirectory>(nullptr, root() + "/fixtures"), volumeOptions());
        QElapsedTimer clock;
        clock.start();
        const auto result = volume.readImage("incomplete.jpg");
        QVERIFY(result.fileBytes > 0);
        QVERIFY(result.pixels.isNull());
        // The former 100 retries slept for at least 3.96 seconds.
        QVERIFY2(clock.elapsed() < 3000, "Invalid buffered image delayed the loader");
    }

    void svgOptions()
    {
        const auto initial = qApp->profile().decode.svg;
        auto restore = qScopeGuard([&] { qApp->profile().decode.setSvg(initial); });
        // Qt supports text. SVG Native targets the restricted icon subset.
        const QByteArray svg =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"128\" height=\"32\" viewBox=\"0 0 128 32\">"
            "<rect width=\"32\" height=\"32\" fill=\"red\"/>"
            "<text x=\"48\" y=\"24\" font-size=\"20\" fill=\"blue\">Qt</text></svg>";
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QVERIFY(writeBytes(directory.filePath("selection.svg"), svg));
        VolumeManager volume(std::make_unique<FileLoaderDirectory>(nullptr, directory.path()), volumeOptions());
        OptionsDialog options(window);
        auto *choice = options.findChild<QComboBox *>("comboBoxHowToLoadSVG");
        QVERIFY(choice);
        for (const QString &method : {QString("imageformat"), QString("qtsvg"), QString("svg-native-loader")}) {
            choice->setCurrentText(method);
            options.reflectResults();
            QCOMPARE(qApp->profile().decode.svg, method);
            volume.setRendering(qApp->profile().decode, qApp->profile().shader.effect);
            const auto image = volume.readImage("selection.svg").pixels;
            QVERIFY(!image.isNull());
            QCOMPARE(image.pixelColor(image.width() / 8, image.height() / 2), QColor(Qt::red));
            if (method == "qtsvg") {
                QImage expected(image.size(), QImage::Format_ARGB32);
                expected.fill(Qt::transparent);
                QPainter painter(&expected);
                QSvgRenderer renderer(svg);
                renderer.render(&painter);
                painter.end();
                QCOMPARE(image, expected);
            }
            QCOMPARE(image.pixelColor(image.width() - 1, image.height() - 1).alpha(), 0);
        }
        qApp->profile().decode.setSvg("qsvg");
        QCOMPARE(qApp->profile().decode.svg, QString("qtsvg"));
    }

    void bitmapAndIconFormats()
    {
        QImage tile(16, 16, QImage::Format_RGB32);
        tile.fill(Qt::white);
        tile.setPixelColor(2, 2, Qt::black);
        const QString base = "fixtures/tile.";
        for (const auto &ext : {"pbm", "pgm", "ppm", "wbmp", "xbm", "xpm", "ico"}) {
            const auto path = base + ext;
            QVERIFY2(tile.save(path), qPrintable(path));
            const QImage read(path);
            QCOMPARE(read.size(), tile.size());
            QCOMPARE(read.pixelColor(2, 2), QColor(Qt::black));
            QCOMPARE(read.pixelColor(10, 10), QColor(Qt::white));
        }

        // A cursor has the same bitmap as an icon, with hotspot coordinates.
        QFile icon(base + "ico");
        QVERIFY(icon.open(QIODevice::ReadOnly));
        auto cursor = icon.readAll();
        QVERIFY(cursor.size() >= 22);
        cursor[2] = 2;
        cursor.replace(10, 4, QByteArray(4, 0));
        QVERIFY(writeBytes(base + "cur", cursor));
        QCOMPARE(QImage(base + "cur").size(), tile.size());

        // A single 16px PNG representation in an Apple icon container.
        QBuffer png;
        QVERIFY(png.open(QIODevice::WriteOnly));
        QVERIFY(tile.save(&png, "png"));
        QByteArray icns;
        QDataStream out(&icns, QIODevice::WriteOnly);
        out.writeRawData("icns", 4);
        out << quint32(png.size() + 16);
        out.writeRawData("icp4", 4);
        out << quint32(png.size() + 8);
        QVERIFY(writeBytes(base + "icns", icns + png.data()));
        QCOMPARE(QImage(base + "icns").size(), tile.size());

        // Two uncompressed BGRA pixels and a TGA 2.0 footer.
        const auto tga = QByteArray::fromHex("000002000000000000000000020001002028"
                                             "0000ffff00ff00ff0000000000000000")
                         + "TRUEVISION-XFILE." + char(0);
        QVERIFY(writeBytes(base + "tga", tga));
        const QImage pixels(base + "tga");
        QCOMPARE(pixels.size(), QSize(2, 1));
        QCOMPARE(pixels.pixelColor(0, 0), QColor(Qt::red));
        QCOMPARE(pixels.pixelColor(1, 0), QColor(Qt::green));

        // Gzip of an SVG with one white 8x8 rectangle.
        const auto svgz = QByteArray::fromBase64(
            "H4sIAAAAAAAACm3MTQqAIBBA4avIHMCR2kSolymbEewHHZyOH+7bPfjg+dbJvGe5WgAWeVZEVbU6"
            "27sSTs45bJ3AaN6FAyxgOGViGRl9TZv8kjlyKQGUsyTA6MckftKAb4xsAAAA");
        QVERIFY(writeBytes(base + "svgz", svgz));
        QCOMPARE(QImage(base + "svgz").size(), QSize(8, 8));
    }

    void navigation()
    {
        if (functionalOnly) {
            window->loadVolume(page(0));
            QTRY_COMPARE(center(), pageColor(0));
            QVERIFY(window->grab().save("viewer.png"));
            window->loadVolume(page(8));
            QTRY_COMPARE(center(), pageColor(8));
            return;
        }
        int before = paints;
        QElapsedTimer clock;
        clock.start();
        window->loadVolume(page(0));
        const double open = waitForPage(0, before, clock);
        QVERIFY(open >= 0);
        measurements["openMs"] = open;
        QVERIFY(window->grab().save("viewer.png"));

        ViewerMetrics::requests = ViewerMetrics::ready = 0;
        interimFrames = 0;
        QJsonArray forward, reverse, resources;
        const int cycles = qMax(1, qEnvironmentVariableIntValue("QV_NAVIGATION_CYCLES"));
        for (int round = 0; round < cycles; ++round) {
            for (int i = 1; i <= 38; ++i) {
                const int pageNumber = i <= 19 ? i : 38 - i;
                before = paints;
                clock.restart();
                action(i <= 19 ? "actionNextPage" : "actionPrevPage")->trigger();
                const double ms = waitForPage(pageNumber, before, clock);
                QVERIFY2(ms >= 0, qPrintable(QString::number(pageNumber)));
                (i <= 19 ? forward : reverse).append(ms);
            }
            resources.append(processSample());
        }
        measurements["forwardMs"] = forward;
        measurements["reverseMs"] = reverse;
        measurements["resources"] = resources;
        measurements["readyPages"] = ViewerMetrics::ready.load();
        measurements["pageRequests"] = ViewerMetrics::requests.load();
        measurements["interimFrames"] = interimFrames;

        auto *slider = window->findChild<QSlider *>("pageSlider");
        QVERIFY(slider);
        QJsonArray jumps;
        for (int index : {14, 6, 18, 3, 10, 0}) {
            before = paints;
            clock.restart();
            slider->setValue(index + 1);
            const double ms = waitForPage(index, before, clock);
            QVERIFY(ms >= 0);
            jumps.append(ms);
        }
        measurements["jumpMs"] = jumps;

        before = paints;
        clock.restart();
        for (int i = 0; i < 8; ++i)
            action("actionNextPage")->trigger();
        const double burst = waitForPage(8, before, clock);
        QVERIFY(burst >= 0);
        measurements["burstMs"] = burst;
    }

    void viewActions()
    {
        const QImage upright = view->viewport()->grab().toImage();
        QElapsedTimer clock;
        clock.start();
        action("actionZoomIn")->trigger();
        QTRY_VERIFY(view->viewport()->grab().toImage() != upright);
        if (!functionalOnly)
            measurements["zoomMs"] = clock.nsecsElapsed() / 1e6;
        const QImage enlarged = view->viewport()->grab().toImage();
        action("actionZoomOut")->trigger();
        QTRY_VERIFY(view->viewport()->grab().toImage() != enlarged);
        if (!action("actionFitting")->isChecked())
            action("actionFitting")->trigger();
        const QImage fitted = view->viewport()->grab().toImage();
        action("actionRotate")->trigger();
        QTRY_VERIFY(view->viewport()->grab().toImage() != fitted);
        for (int i = 0; i < 3; ++i)
            action("actionRotate")->trigger();
        QTRY_COMPARE(view->viewport()->grab().toImage(), fitted);
        action("actionDualView")->trigger();
        QTRY_VERIFY(qApp->profile().view.dual);
        QTRY_VERIFY(view->scene()->items().size() >= 2);
        QVERIFY(window->grab().save("dual.png"));
        action("actionDualView")->trigger();
        QTRY_VERIFY(!qApp->profile().view.dual);
        action("actionFullscreen")->trigger();
        QTRY_VERIFY(window->isFullScreen());
        action("actionFullscreen")->trigger();
        QTRY_VERIFY(!window->isFullScreen());
        const int before = paints;
        clock.restart();
        window->resize(1160, 780);
        QVERIFY(waitForPage(8, before, clock) >= 0);
        if (!functionalOnly)
            measurements["resizeMs"] = clock.nsecsElapsed() / 1e6;
    }

#ifdef QV_WITH_LUMINOR
    void adjustmentPixels()
    {
        QImage ramp(256, 17, QImage::Format_ARGB32);
        for (int y = 0; y < ramp.height(); ++y)
            for (int x = 0; x < ramp.width(); ++x)
                ramp.setPixel(x, y, qRgba(x, 255 - x, y, x ^ 0x55));

        QJsonObject hashes;
        const auto check = [&](QString key, float brightness, float contrast, float gamma) {
            const auto result = QLuminor::toLuminor(ramp, brightness, contrast, gamma);
            QCOMPARE(result.size(), ramp.size());
            QCOMPARE(result.format(), ramp.format());
            for (int x = 0; x < ramp.width(); ++x) {
                const auto color = result.pixelColor(x, 0);
                const double level = ((x + brightness) / 255.0 - 0.5) * contrast + 0.5;
                const int expected = int(255 * std::pow(qBound(0., level, 1.), 1. / gamma));
                QVERIFY(qAbs(color.red() - expected) <= 1);
                QCOMPARE(color.alpha(), x ^ 0x55);
            }
            const QByteArrayView pixels(reinterpret_cast<const char *>(result.constBits()), result.sizeInBytes());
            hashes[key] = QString::fromLatin1(QCryptographicHash::hash(pixels, QCryptographicHash::Sha256).toHex());
        };
        check("brightness", 20, 1, 1);
        check("contrast", 0, 0.75f, 1);
        check("gamma", 0, 1, 2);
        measurements["adjustments"] = hashes;
    }

    void adjustmentLayout_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<QImage::Format>("format");
        QTest::newRow("padded-rgb") << 19 << QImage::Format_RGB888;
        QTest::newRow("padded-gray") << 17 << QImage::Format_Grayscale8;
        QTest::newRow("rgb32") << 19 << QImage::Format_RGB32;
        QTest::newRow("narrow-rgba") << 2 << QImage::Format_ARGB32;
    }

    void adjustmentLayout()
    {
        QFETCH(int, width);
        QFETCH(QImage::Format, format);
        QImage source(width, 17, format);
        source.fill(QColor(48, 48, 48));
        source.setColorSpace(QColorSpace::SRgb);
        const auto result = QLuminor::toLuminor(source, 20, 1, 1);
        QCOMPARE(result.size(), source.size());
        for (int y = 0; y < result.height(); ++y) {
            const auto color = result.pixelColor(width - 1, y);
            QVERIFY(qAbs(color.red() - 68) <= 1);
            QCOMPARE(color.alpha(), 255);
        }
        QCOMPARE(result.colorSpace(), source.colorSpace());
    }

    void adjustmentControls()
    {
        auto *toggle = action("actionShowRetouchWindow");
        toggle->trigger();
        QTRY_VERIFY(toggle->isChecked());
        auto *reset = window->findChild<QPushButton *>("resetButton");
        QVERIFY(reset);
        QTRY_COMPARE(center(), pageColor(8));
        for (const char *name : {"sliderBrightness", "sliderContrast", "sliderGamma"}) {
            auto *slider = window->findChild<QSlider *>(name);
            QVERIFY(slider);
            QCOMPARE(slider->value(), 0);
            slider->setValue(15);
            QTRY_VERIFY(center() != pageColor(8));
            reset->click();
            QCOMPARE(slider->value(), 0);
            QTRY_COMPARE(center(), pageColor(8));
        }
        toggle->trigger();
        QTRY_VERIFY(!toggle->isChecked());
    }
#endif

    void switchDockedPanels()
    {
        auto *splitter = window->findChild<QSplitter *>("catalogSplitter");
        QVERIFY(splitter);
        const auto cleanup = qScopeGuard([&] { window->closeAllDockedWindow(); });
        window->createFolderWindow(true, root());
        auto *folder = window->findChild<FolderWindow *>();
        QVERIFY(folder);
        QPointer<FolderWindow> old = folder;
        window->createCatalogWindow(true);
        QCOMPARE(qApp->profile().window.startupPanel, qvEnums::CatalogStartup);
        QVERIFY(!action("actionShowFolder")->isChecked());
        QCOMPARE(splitter->count(), 2);
        QTRY_VERIFY(!old);
        QPointer<CatalogWindow> catalog = window->findChild<CatalogWindow *>();
        QVERIFY(catalog);
        window->createFolderWindow(true, root());
        QCOMPARE(qApp->profile().window.startupPanel, qvEnums::FolderStartup);
        QCOMPARE(splitter->count(), 2);
        QTRY_VERIFY(!catalog);
        QPointer<FolderWindow> current = window->findChild<FolderWindow *>();
        QVERIFY(current);
        current->close();
        QVERIFY(!action("actionShowFolder")->isChecked());
        QCOMPARE(splitter->count(), 1);
        QTRY_VERIFY(!current);
    }

#ifdef QV_WITH_LUMINOR
    void closeAdjustmentPanel()
    {
        auto *toggle = action("actionShowRetouchWindow");
        const auto cleanup = qScopeGuard([&] { if (toggle->isChecked()) toggle->trigger(); });
        for (int i = 0; i < 3; ++i) {
            window->createBrightnessWindow(false);
            QPointer<BrightnessWindow> panel;
            for (auto *widget : QApplication::topLevelWidgets()) {
                if (auto *candidate = qobject_cast<BrightnessWindow *>(widget))
                    panel = candidate;
            }
            QVERIFY(panel && panel->isVisible());
            QVERIFY(toggle->isChecked());
            panel->close();
            QVERIFY(!toggle->isChecked());
            QTRY_VERIFY(!panel);
            QCOMPARE(qApp->profile().window.startupPanel, qvEnums::NoViewStartup);
        }
    }
#endif

    void exif()
    {
        auto *open = action("actionOpenExif");
        window->loadVolume(page(2));
        QTRY_VERIFY(window->windowTitle().contains("02.png"));
        open->trigger();
        QVERIFY(!window->findChild<QWidget *>("ExifDialog"));

        window->loadVolume(root() + "/fixtures/formats/oriented.jpg");
        QTRY_VERIFY(window->windowTitle().contains("oriented.jpg"));
        for (int i = 0; i < 3; ++i) {
            open->trigger();
            QPointer<QWidget> panel = window->findChild<QWidget *>("ExifDialog");
            QVERIFY(panel);
            QTRY_VERIFY(panel->isVisible() && open->isChecked());
            if (i == 0)
                QVERIFY(window->grab().save("exif.png"));
            auto *box = panel->findChild<QDialogButtonBox *>("buttonBox");
            QVERIFY(box && box->button(QDialogButtonBox::Close));
            QTest::mouseClick(box->button(QDialogButtonBox::Close), Qt::LeftButton);
            QVERIFY(!open->isChecked());
            QTRY_VERIFY(panel.isNull());
        }
    }

    void animation()
    {
        // Two 2x2 frames with 100 ms delays, an infinite loop and a shared
        // red/blue palette. A clear code before each pixel keeps LZW at 3 bits.
        const auto gif = QByteArray::fromHex(
            "47494638396102000200800000ff00000000ff"
            "21ff0b4e45545343415045322e300301000000"
            "21f904000a0000002c00000000020002000002040441100500"
            "21f904000a0000002c00000000020002000002040cc33005003b");
        QVERIFY(QDir().mkpath("fixtures/animation"));
        const QString file = root() + "/fixtures/animation/cycle.gif";
        QVERIFY(writeBytes(file, gif));
        QImageReader reader(file);
        QCOMPARE(reader.imageCount(), 2);
        if (functionalOnly)
            QSKIP("Animation fixture ready, frame timing requires -ViewerRuns");
        window->loadVolume(file);
        QElapsedTimer clock;
        clock.start();
        int before = -1;
        double last = 0;
        QJsonArray deltas;
        QColor previous;
        while (clock.elapsed() < 3000 && deltas.size() < 6) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            if (before != paints) {
                const auto color = center();
                before = paints;
                if ((color == Qt::red || color == Qt::blue) && color != previous) {
                    const double now = clock.nsecsElapsed() / 1e6;
                    if (previous.isValid())
                        deltas.append(now - last);
                    previous = color;
                    last = now;
                }
            }
            QThread::msleep(1);
        }
        QCOMPARE(deltas.size(), 6);
        measurements["frameIntervalsMs"] = deltas;
    }

    void decode()
    {
        QJsonArray rows;
        const auto measure = [&](const QString &source, const QByteArray &bytes, double readMs) {
            QBuffer buffer;
            buffer.setData(bytes);
            QVERIFY(buffer.open(QIODevice::ReadOnly));
            QElapsedTimer clock;
            clock.start();
            QImageReader reader(&buffer);
            reader.setAutoTransform(true);
            QImage image = reader.read();
            const double decode = clock.nsecsElapsed() / 1e6;
            QVERIFY2(!image.isNull(), qPrintable(source + ": " + reader.errorString()));
            clock.restart();
            if (image.colorSpace().isValid())
                image.convertToColorSpace(QColorSpace::SRgb);
            image.convertTo(QImage::Format_ARGB32);
            const double convert = clock.nsecsElapsed() / 1e6;
            clock.restart();
            const auto scaled = image.scaled(1024, 740, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            const double scale = clock.nsecsElapsed() / 1e6;
            QVERIFY(!scaled.isNull());
            const QByteArrayView pixels(reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes());
            const auto hash = QCryptographicHash::hash(pixels, QCryptographicHash::Sha256);
            rows.append(QJsonObject{{"source", source}, {"bytes", bytes.size()},
                                    {"width", image.width()}, {"height", image.height()},
                                    {"readMs", readMs}, {"decodeMs", decode},
                                    {"convertMs", convert}, {"scaleMs", scale},
                                    {"pixelSha256", QString::fromLatin1(hash.toHex())}});
        };
        const auto measureFiles = [&](const QString &prefix, const QString &path, QStringList names) {
            for (const auto &name : names) {
                QFile file(QDir(path).filePath(name));
                QElapsedTimer clock;
                clock.start();
                QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
                const auto bytes = file.readAll();
                measure(prefix + name, bytes, clock.nsecsElapsed() / 1e6);
            }
        };
        const QDir formats("fixtures/formats");
        measureFiles("generated/", formats.path(), formats.entryList(QDir::Files, QDir::Name));
        const auto heif = qEnvironmentVariable("QV_TEST_HEIF");
        if (!heif.isEmpty())
            measureFiles("sample/", heif, {"example.heic", "example.avif", "RGBA_12__128x128.heif"});
        const auto extra = qEnvironmentVariable("QV_WORKLOAD");
        if (!extra.isEmpty()) {
            const auto files = QDir(extra).entryList(QDir::Files, QDir::Name);
            QVERIFY(!files.isEmpty());
            measureFiles("extra/", extra, files);
        }
        QElapsedTimer clock;
        clock.start();
        FileLoaderArchive archive(nullptr, qEnvironmentVariable("QV_TEST_ZIP"));
        QCOMPARE(archive.contents().size(), 1);
        QMutex mutex;
        const auto member = archive.getFile(archive.contents().first(), mutex);
        measure("archive/test.bmp", member, clock.nsecsElapsed() / 1e6);
        measurements["decode"] = rows;
    }

    void catalogFormats()
    {
        // The cover workers can discover installed readers concurrently.
        // Other classifiers must also work before any worker starts.
        QCOMPARE(ImageFormats::hint("cover.JPEG"), QByteArray("jpg"));
        QVERIFY(ImageFormats::hasRawMetadata("cover.NEF"));
        QCOMPARE(ImageFormats::hint("cover.png"), QByteArray("png"));
        QVERIFY(!ImageFormats::hasRawMetadata("cover.png"));
    }

    void catalog()
    {
        auto *manager = window->findChild<ThumbnailManager *>();
        QVERIFY(manager);
        CatalogRecord request{};
        request.name = "Verification";
        request.path = root() + "/fixtures/books";
        // Make more books than workers. Delayed jobs must retain their own paths
        // and volume IDs after the dispatch loop has moved to the next book.
        constexpr int books = 12;
        for (int i = 0; i < books; ++i) {
            const auto directory = request.path + "/" + QString::number(i);
            QVERIFY(QDir().mkpath(directory));
            QVERIFY(QFile::copy(page(i), directory + "/cover.png"));
        }
        if (functionalOnly) {
            // The edit, navigation and shutdown tests need a populated catalog.
            auto *job = manager->createCatalogAsync({request}, volumeOptions());
            QVERIFY(job);
            QTRY_VERIFY_WITH_TIMEOUT(job->isFinished(), 15000);
            QVERIFY(job->future().resultCount() == 1 && job->result().created);
            return;
        }
        auto *pool = QThreadPool::globalInstance();
        const int threads = pool->maxThreadCount();
        pool->setMaxThreadCount(3);
        const auto restoreThreads = qScopeGuard([&] { pool->setMaxThreadCount(threads); });
        QElapsedTimer clock;
        clock.start();
        auto *watcher = manager->idleCatalogWatcher();
        QVERIFY(watcher);
        QTimer poll;
        poll.setInterval(1);
        double last = 0, longest = 0;
        connect(&poll, &QTimer::timeout, &poll, [&] {
            const double elapsed = clock.nsecsElapsed() / 1e6;
            longest = qMax(longest, elapsed - last);
            last = elapsed;
        });
        connect(watcher, &QFutureWatcherBase::progressTextChanged, &poll, [&] {
            if (!measurements.contains("firstProgressMs"))
                measurements["firstProgressMs"] = clock.nsecsElapsed() / 1e6;
        });
        poll.start();
        QSignalSpy finished(watcher, &QFutureWatcherBase::finished);
        QCOMPARE(manager->createCatalogAsync({request}, volumeOptions()), watcher);
        QVERIFY(finished.wait(15000));
        poll.stop();
        const auto results = watcher->future().results();
        QCOMPARE(results.size(), 1);
        const auto catalog = results.first();
        const double elapsed = clock.nsecsElapsed() / 1e6;
        QVERIFY(catalog.created);
        QVERIFY(manager->catalogs().contains(catalog.id));
        const auto volumes = manager->volumes();
        QSet<int> seen;
        for (const auto &volume : volumes) {
            if (volume.thumbnail.isEmpty())
                continue;
            bool ok;
            const int index = QFileInfo(volume.path).fileName().toInt(&ok);
            QVERIFY2(ok, qPrintable(volume.path));
            const auto cover = QImage::fromData(volume.thumbnail);
            QVERIFY(!cover.isNull());
            if (seen.isEmpty())
                measurements["firstThumbnailMs"] = clock.nsecsElapsed() / 1e6;
            QCOMPARE(volume.catalogId, catalog.id);
            const auto color = cover.pixelColor(cover.rect().center());
            QVERIFY(qAbs(color.red() - pageColor(index).red()) <= 3);
            seen.insert(index);
        }
        QCOMPARE(seen.size(), books);
        QVERIFY2(measurements["firstThumbnailMs"].toDouble(-1) >= elapsed,
                 "A usable cover must come from the completed catalog");
        measurements["catalogMs"] = elapsed;
        measurements["catalogEventGapMs"] = qMax(longest, elapsed - last);
        measurements["covers"] = seen.size();
        measurements["volumes"] = volumes.size();

        // Request cancellation while covers are still queued. Wait for the
        // future to finish and for child jobs to drain before checking state.
        request.name = "Cancel";
        const auto count = manager->catalogs().size();
        QSignalSpy stopped(watcher, &QFutureWatcherBase::finished);
        QCOMPARE(manager->createCatalogAsync({request}, volumeOptions()), watcher);
        clock.restart();
        manager->cancelCreateCatalogAsync();
        QVERIFY(stopped.wait(15000));
        QVERIFY(watcher->isCanceled());
        QVERIFY(pool->waitForDone(15000));
        measurements["cancelMs"] = clock.nsecsElapsed() / 1e6;
        QCOMPARE(manager->catalogs().size(), count);
    }

    void fileAssociations()
    {
        // Read only from this test directory. Never apply changes or invoke
        // the administrator helper or Windows' default-apps panel.
        const auto previous = FileAssocDialog::RegFormat;
        FileAssocDialog::RegFormat = QSettings::IniFormat;
        auto restore = qScopeGuard([&] { FileAssocDialog::RegFormat = previous; });
        FileAssocDialog dialog;
        auto *all = dialog.findChild<QPushButton *>("btnAllOn");
        auto *none = dialog.findChild<QPushButton *>("btnAllOff");
        QVERIFY(all && none);
        all->click();
        const auto selected = dialog.enumrateFormats();
        QVERIFY(selected.contains("Jpeg") && selected.contains("Png"));
        const auto plugins = QDir(qEnvironmentVariable("QV_TEST_BIN") + "/imageformats");
        for (const QString &format : {QString("Jxl"), QString("Avif"), QString("Heic"), QString("Heif")}) {
            const bool available = plugins.exists(format == "Jxl" ? "qjxl.dll" : "qheif.dll");
            auto *box = dialog.findChild<QCheckBox *>("checkBox" + format);
            QVERIFY(box);
            QCOMPARE(box->isHidden(), !available);
            QCOMPARE(selected.contains(format), available);
        }
        none->click();
        QVERIFY(dialog.enumrateFormats().isEmpty());
        const auto app = QDir::toNativeSeparators(root() + "/QuickViewer.exe");
        QCOMPARE(dialog.getExecuteApplication(), "\"" + app + "\" \"%1\"");
        const auto icon = QDir::toNativeSeparators(root() + "/iconengines/qv_jpeg.ico");
        QCOMPARE(dialog.getIconPath("qv_jpeg.ico"), "\"" + icon + "\"");
    }

    void chineseZoomLabel()
    {
        auto *selector = qApp->languageSelector();
        const auto original = qApp->profile().ui.language;
        const auto restore = qScopeGuard([&] { selector->resetTranslator(original); });
        selector->resetTranslator("Chinese");
        QCOMPARE(action("actionShowRetouchWindow")->text(), QString("调整亮度、对比度或伽马值"));
        QCOMPARE(action("actionScrollWithCursorWhenZooming")->text(), QString("缩放时跟随鼠标指针滚动"));
    }

    void missingTextCatalog()
    {
        auto *selector = qApp->languageSelector();
        const auto initial = qApp->profile().ui.language;
        const auto force = selector->ForceUseText();
        const auto restore = qScopeGuard([&] {
            selector->setForceUseText(force);
            selector->resetTranslator(initial);
        });
        selector->setForceUseText(true);
        selector->resetTranslator("Spanish");
        auto *files = window->findChild<QMenu *>("menuFile");
        QVERIFY(files);
        QCOMPARE(files->title(), QString("&Archivo"));
    }

    void missingTheme()
    {
        const auto theme = qApp->profile().ui.theme;
        const auto restore = qScopeGuard([&] { qApp->setUiTheme(theme); });
        qApp->setUiTheme("Dark");
        QVERIFY(!qApp->styleSheet().isEmpty());
        qApp->setUiTheme("UnknownTheme");
        QCOMPARE(qApp->profile().ui.theme, QString("Default"));
        QFile fallback(":/themes/Default.qss");
        QVERIFY(fallback.open(QIODevice::ReadOnly));
        QCOMPARE(qApp->styleSheet(), QString::fromUtf8(fallback.readAll()));
    }


    void versionHelp()
    {
        QDesktopServices::setUrlHandler("https", this, "captureVersionUrl");
        const auto restore = qScopeGuard([] { QDesktopServices::unsetUrlHandler("https"); });
        action("actionCheckVersion")->trigger();
        QCOMPARE(property("versionUrl").toUrl(),
                 QUrl("https://raw.githubusercontent.com/juhaase/quickviewer/master/CHANGELOG.md"));
    }

    void languageMenu()
    {
        auto *languages = window->findChild<QMenu *>("menuChange_Language");
        auto *files = window->findChild<QMenu *>("menuFile");
        auto *next = action("actionNextPage");
        QVERIFY(languages && files && next);
        const auto shortcuts = next->shortcuts();
        const auto original = qApp->profile().ui.language;
        const auto choice = [languages](const QString &name) -> QAction * {
            for (auto *item : languages->actions()) {
                if (item->text() == name)
                    return item;
            }
            return nullptr;
        };
        auto *initial = choice(original);
        auto *english = choice("English");
        auto *spanish = choice("Spanish");
        QVERIFY2(initial && english && spanish, qPrintable(qApp->getTranslationPath()));
        auto restore = qScopeGuard([&] { initial->trigger(); });
        english->trigger();
        QCOMPARE(qApp->profile().ui.language, QString("English"));
        const auto originalTitle = files->title();
        QVERIFY(!originalTitle.isEmpty());
        spanish->trigger();
        QCOMPARE(qApp->profile().ui.language, QString("Spanish"));
        QVERIFY(spanish->isChecked() && !english->isChecked());
        QCOMPARE(files->title(), QString("&Archivo"));
        QDialogButtonBox buttons(QDialogButtonBox::Cancel);
        QCOMPARE(buttons.button(QDialogButtonBox::Cancel)->text().remove('&'), QString("Cancelar"));
        QVERIFY(files->title() != originalTitle);
        QCOMPARE(next->shortcuts(), shortcuts);
        english->trigger();
        QCOMPARE(files->title(), originalTitle);
        QCOMPARE(next->text(), QString("&Next page"));
        QDialogButtonBox restored(QDialogButtonBox::Cancel);
        QCOMPARE(restored.button(QDialogButtonBox::Cancel)->text().remove('&'), QString("Cancel"));
        QVERIFY(english->isChecked() && !spanish->isChecked());
        QCOMPARE(next->shortcuts(), shortcuts);
    }

    void readingProgress()
    {
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        QString announced;
        bool paintedBeforeVolume = false;
        QObject observer;
        connect(manager, &PageManager::volumeChanged, &observer,
                [&](const QString &path) { announced = path; });
        connect(manager, &PageManager::readyForPaint, &observer, [&] {
            if (announced.isEmpty() || announced != manager->volumePath())
                paintedBeforeVolume = true;
        });
        QElapsedTimer clock;
        clock.start();
        const int before = paints;
        window->loadVolume(page(4));
        QVERIFY(waitForPage(4, before, clock) >= 0);
        QVERIFY(!paintedBeforeVolume);
        action("actionNextPage")->trigger();
        QTRY_COMPARE(center(), pageColor(5));
        qApp->bookshelfManager()->save();
        const auto loaded = BookProgressManager::load(root() + "/progress.ini");
        const auto key = QFileInfo(page(5)).absolutePath();
        QVERIFY(loaded.contains(key));
        QCOMPARE(loaded.value(key).Current, 5);
        QCOMPARE(loaded.value(key).Pages, 20);

        if (qEnvironmentVariableIntValue("QV_TEST_HANDOFF") == 1)
            verifyFileHandoff();
    }

    void idleSingleInstance()
    {
        // Waiting for another launch must not reserve an image worker.
        QVERIFY(QThreadPool::globalInstance()->waitForDone(3000));
    }

    void isolatedProgress()
    {
        const auto path = root() + "/alternate.ini";
        const auto key = root() + "/alternate";
        BookProgressManager progress(nullptr, path);
        progress.insert(key, {"Alternate", key, "01.png", 4, 1, false});
        progress.save();
        BookProgressManager reopened(nullptr, path);
        QVERIFY(reopened.contains(key));
        QCOMPARE(reopened.at(key).Current, 1);
        QVERIFY(!qApp->bookshelfManager()->contains(key));
    }

    void progressAtStartup()
    {
        const auto key = QFileInfo(page(5)).absolutePath();
        auto *books = qApp->bookshelfManager();
        BookProgress saved{"Pages", key, "05.png", 20, 5, false};
        books->insert(key, saved);
        books->save();

        // The first window can open a volume before the event loop starts.
        BookProgressManager reopened(qApp, root() + "/progress.ini");
        QVERIFY(reopened.contains(key));
        QCOMPARE(reopened.at(key).Current, 5);
        saved.Current = 6;
        reopened.insert(key, saved);
        QCoreApplication::processEvents();
        QCOMPARE(reopened.at(key).Current, 6);
    }

    void incompleteProgress()
    {
        QSettings settings(qApp->getFilePathOfApplicationSetting(PROGRESS_INI), QSettings::IniFormat);
        const auto restore = qScopeGuard([&] {
            settings.remove("Blank");
            settings.remove("Empty");
            settings.remove("Valid");
            settings.sync();
        });
        settings.setValue("Blank/Title", "No path");
        settings.setValue("Empty/Path", "empty");
        settings.setValue("Empty/Pages", 0);
        settings.setValue("Valid/Path", "later");
        settings.setValue("Valid/Pages", 5);
        settings.setValue("Valid/Current", 1);
        settings.sync();
        const auto loaded = BookProgressManager::load(root() + "/progress.ini");
        QVERIFY(loaded.contains("later"));
        QVERIFY(!loaded.contains("empty"));
        QCOMPARE(loaded.value("later").Current, 1);
    }

    void resumeByName()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(dir.mkpath("."));
        for (int i = 1; i <= 5; ++i)
            QVERIFY(QFile::copy(page(i), dir.filePath(QString::number(i) + ".png")));
        // The user had reached 3.png before a new page sorted ahead of it.
        BookProgress saved{"Book", dir.path(), "3.png", 4, 1, false};
        qApp->bookshelfManager()->insert(dir.path(), saved);
        QVERIFY(pages->loadVolume(dir.path()));
        QCOMPARE(pages->currentPageName(), QString("3.png"));
        QTRY_COMPARE(center(), pageColor(3));
        QVERIFY(pages->loadVolume(dir.path() + "::2.png"));
        QTRY_COMPARE(center(), pageColor(2));
    }

    void saveAfterIncompleteProgress()
    {
        QSettings settings(qApp->getFilePathOfApplicationSetting(PROGRESS_INI), QSettings::IniFormat);
        const auto key = QFileInfo(page(0)).absolutePath();
        settings.setValue("Volume_9999/Path", key);
        settings.setValue("Volume_9999/Pages", 20);
        settings.setValue("Volume_9999/Current", 1);
        settings.sync();
        const auto restore = qScopeGuard([&] { settings.remove("Volume_9999"); });
        BookProgressManager reopened(qApp, root() + "/progress.ini");
        auto book = reopened.at(key);
        QCOMPARE(book.Current, 1);
        book.Current = 3;
        reopened.insert(key, book);
        reopened.save();
        QCOMPARE(BookProgressManager::load(root() + "/progress.ini").value(key).Current, 3);
    }

    void exclusiveMenuChoices()
    {
        auto check = [&](const char *first, const char *second, auto selected, auto read) {
            action(first)->trigger();
            action(second)->trigger();
            action(second)->trigger();
            QVERIFY(!action(first)->isChecked());
            QVERIFY(action(second)->isChecked());
            QCOMPARE(read(), selected);
        };
        check("actionCatalogViewIconNoText", "actionCatalogViewList", qvEnums::List,
              [] { return qApp->profile().catalog.viewMode; });
        action("actionCatalogViewIcon")->trigger();
        check("actionShaderNearestNeighbor", "actionShaderCpuSpline36", qvEnums::CpuSpline36,
              [] { return qApp->profile().shader.effect; });
        action("actionShaderBilinear")->trigger();
        check("actionSortByFileSizeDescending", "actionSortByFileName", qvEnums::SortByFileName,
              [] { return qApp->profile().files.order; });
    }

    void isolatedProfile()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings settings(directory.filePath("viewer.ini"), QSettings::IniFormat);
        const auto defaults = ViewerProfile::read(settings, 1920);
        QCOMPARE(defaults.decode.textureLimit, 4096);
        QCOMPARE(ViewerProfile::read(settings, 3840).decode.textureLimit, 8064);
        settings.setValue("View/ImageFitMode", "NotAFitMode");
        settings.setValue("View/BackgroundColor", "invalid");
        settings.setValue("View/HowToLoadSVG", "qsvg");
        settings.setValue("View/HideMenuBarParmanently", true);
        settings.setValue("File/MaxBookmarkCount", -1);
        settings.setValue("File/MaxHistoryCount", -5);
        settings.setValue("Extension/Custom", "preserved");
        auto profile = ViewerProfile::read(settings, 1920);
        QCOMPARE(profile.view.fitMode, defaults.view.fitMode);
        QCOMPARE(profile.view.background, defaults.view.background);
        QCOMPARE(profile.decode.svg, QString("qtsvg"));
        QVERIFY(profile.window.hideMenuBarPermanently);
        QCOMPARE(profile.history.limit, 0);
        QCOMPARE(profile.bookmarks.limit, 0);
        profile.bookmarks.remember("book");
        QVERIFY(profile.bookmarks.items.isEmpty());

        profile.write(settings);
        QVERIFY(!settings.contains("Catalog/CatalogDatabasePath"));
        QCOMPARE(settings.value("Extension/Custom").toString(), QString("preserved"));
        QCOMPARE(settings.value("View/ImageFitMode").toString(), QString("FitToRect"));
        QCOMPARE(settings.value("View/HowToLoadSVG").toString(), QString("qtsvg"));
        QVERIFY(settings.value("View/HideMenuBarParmanently").toBool());
    }

    void recentPaths()
    {
        RecentPaths history{2, {}};
        RecentPaths bookmarks{20, {}};
        const QString path = "shelf/one.cbz::page1.png";
        for (const auto &item : QStringList{path, "two", QDir::toNativeSeparators(path), "three"}) {
            history.remember(item);
            bookmarks.remember(item);
        }
        QCOMPARE(history.items, QStringList({"three", path}));
        QCOMPARE(bookmarks.items, QStringList({"three", path, "two"}));
        history.limit = 0;
        history.remember("four");
        QVERIFY(history.items.isEmpty());
    }

    void historyMenu()
    {
        auto &history = qApp->profile().history;
        const auto saved = history;
        const auto restore = qScopeGuard([&] {
            history = saved;
            window->makeHistoryMenu();
        });
        const QString path = "shelf/one & two.cbz";
        history.remember(path);
        window->makeHistoryMenu();
        auto *menu = window->findChild<QMenu *>("menuHistory");
        QVERIFY(menu && !menu->actions().isEmpty());
        QCOMPARE(menu->actions().first()->data().toString(), path);
        QVERIFY(menu->actions().first()->text().endsWith("one && two.cbz"));
    }

    void openLocation_data()
    {
        QTest::addColumn<QString>("book");
        QTest::addColumn<QString>("suffix");
        QTest::addColumn<bool>("bookmark");
        QTest::addColumn<QString>("expected");
        QTest::newRow("bookmark") << QString("book") << QString("/second.png") << true << QString("second.png");
        QTest::newRow("member") << QString("book") << QString("::second.png") << false << QString("second.png");
        QTest::newRow("directory") << QString("book.png") << QString() << false << QString("first.png");
    }

    void openLocation()
    {
        QFETCH(QString, book);
        QFETCH(QString, suffix);
        QFETCH(bool, bookmark);
        QFETCH(QString, expected);
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        const bool disabled = qApp->profile().files.disableHistory;
        const auto restore = qScopeGuard([&] { qApp->profile().files.disableHistory = disabled; });
        qApp->profile().files.disableHistory = true;

        QVERIFY(liveFolders.isValid());
        const auto folder = liveFolders.filePath(QString("location-%1/").arg(QTest::currentDataTag()) + book);
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(QFile::copy(page(1), folder + "/first.png"));
        QVERIFY(QFile::copy(page(2), folder + "/second.png"));
        const auto path = folder + suffix;
        if (bookmark) {
            QAction action;
            action.setData(path);
            window->onMenuLoadBookmark_triggered(&action);
        } else {
            window->loadVolume(path);
        }
        QTRY_COMPARE(pages->currentPagePath(), QDir::toNativeSeparators(folder + "/" + expected));
    }

    void cachedSortOrder()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        const auto restore = qScopeGuard([&] { action("actionSortByFileName")->trigger(); });
        QVERIFY(!pages->loadVolume(liveFolders.filePath("missing")));
        action("actionSortByModifiedTime")->trigger();
        QCOMPARE(qApp->profile().files.order, qvEnums::SortByModifiedTime);
        const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.cbz");
        const auto book = liveFolders.filePath("sorted.cbz");
        QVERIFY(QFile::copy(src, book));
        QVERIFY(pages->loadVolume(book));
        QTRY_COMPARE(center(), pageColor(12));
        QVERIFY(pages->loadVolume(QFileInfo(page(0)).absolutePath()));
        action("actionSortByFileNameDescending")->trigger();
        QTRY_COMPARE(center(), pageColor(19));
        action("actionSortByFileSize")->trigger();
        QVERIFY(pages->loadVolume(book));
        QCOMPARE(pages->currentPageName(), QString("chapter 1/page1.bmp"));
        action("actionNextPage")->trigger();
        QTRY_COMPARE(center(), pageColor(2));
        action("actionSortByFileSize")->trigger();
        QCOMPARE(pages->currentPage(), 1);
    }

    void lateResizeResult()
    {
        FittedRaster cache;
        const FittedRaster::Key older{1, {12, 8}, qvEnums::CpuBicubic};
        const FittedRaster::Key newer{2, {12, 8}, qvEnums::CpuBicubic};
        QImage first(older.target, QImage::Format_RGB32);
        QImage second(newer.target, QImage::Format_RGB32);
        first.fill(Qt::red);
        second.fill(Qt::blue);

        QVERIFY(cache.prepare(older));
        QVERIFY(cache.prepare(newer));
        cache.finish(newer, second);
        cache.finish(older, first);
        QVERIFY(!cache.prepare(newer));
        QCOMPARE(cache.pixels(), second);

        auto changed = newer;
        changed.effect = qvEnums::CpuSpline36;
        QVERIFY(cache.prepare(changed));
        QVERIFY(cache.pixels().isNull());
        cache.finish(changed, {});
        QVERIFY(!cache.prepare(changed)); // Do not retry a failing filter every paint.
        changed.target.rwidth() += 1;
        QVERIFY(cache.prepare(changed));
    }

    void fittedImage_data()
    {
        QTest::addColumn<bool>("replace");
        QTest::newRow("reuse") << false;
        QTest::newRow("changed-source") << true;
    }

    void fittedImage()
    {
        QFETCH(bool, replace);
        QGraphicsScene scene;
        QImage source(160, 120, QImage::Format_RGB32);
        source.fill(Qt::red);
        ImageContent image(source, "test", source.size(), 0);
        const PageLayout layout{{80, 60}, qvEnums::FitToRect, 1, 1, false, false, false, false};
        image.resizeToFit(layout.viewport, qvEnums::CpuBicubic);
        QCOMPARE(image.fitted.pixels().size(), layout.viewport);
        const auto prefetched = image.fitted.pixels().cacheKey();
        if (replace)
            image.pixels.fill(Qt::blue);
        PageContent page(scene, std::move(image));
        page.setPageLayout(layout, 0, 0, qvEnums::CpuBicubic, {});
        const auto &raster = page.image().fitted.pixels();
        QCOMPARE(raster.pixelColor(20, 20), replace ? QColor(Qt::blue) : QColor(Qt::red));
        QCOMPARE(raster.cacheKey() != prefetched, replace);
    }

    void fullscreenCaption()
    {
        QGraphicsScene scene;
        {
            const QImage image(10, 10, QImage::Format_RGB32);
            PageContent page(scene, ImageContent(image, "sample", image.size(), 0));
            page.setSignage("sample (1/2)", {0, 0, 600, 400}, PageLayout::Right);
            QPointer<QGraphicsTextItem> label;
            for (auto *item : scene.items()) {
                if (auto *text = qgraphicsitem_cast<QGraphicsTextItem *>(item))
                    label = text;
            }
            QVERIFY(label);
            QCOMPARE(label->toPlainText(), QString("sample (1/2)"));
            QCOMPARE(qRound(label->sceneBoundingRect().right()), 599);
            page.setSignage("sample (1/2)", {0, 0, 900, 600}, PageLayout::Right);
            QCOMPARE(qRound(label->sceneBoundingRect().right()), 899);
            page.setSignage("sample (1/123)", {0, 0, 900, 600}, PageLayout::Left);
            QCOMPARE(label->toPlainText(), QString("sample (1/123)"));
            QCOMPARE(qRound(label->sceneBoundingRect().left()), 0);
            page.setSignage({}, {0, 0, 900, 600}, PageLayout::Left);
            QVERIFY(!label);
        }
        QVERIFY(scene.items().isEmpty());
    }

    void pageCaptions_data()
    {
        QTest::addColumn<QString>("format");
        QTest::addColumn<bool>("rtl");
        QTest::newRow("literal") << QString("%p %x %") << false;
        QTest::newRow("spread") << QString("%n %Q%2 | %Q%2ignored") << false;
        QTest::newRow("reverse") << QString("%n %Q%2 | %Q%2ignored") << true;
        QTest::newRow("status") << QString("title %n") << false;
    }

    void pageCaptions()
    {
        QFETCH(QString, format);
        QFETCH(bool, rtl);
        auto *pages = window->findChild<PageManager *>();
        auto *status = action("actionShowStatusBar");
        QVERIFY(pages && status);
        auto &profile = qApp->profile();
        const auto oldWindow = profile.window;
        const auto oldView = profile.view;
        const bool disabled = profile.files.disableHistory;
        const auto restore = qScopeGuard([&] {
            if (status->isChecked() != oldWindow.showStatusBar)
                status->trigger();
            profile.window = oldWindow;
            profile.view = oldView;
            profile.files.disableHistory = disabled;
        });
        if (!status->isChecked())
            status->trigger();
        profile.files.disableHistory = true;
        profile.view.dual = true;
        profile.view.rightToLeft = rtl;
        profile.view.coverAlone = false;
        profile.window.titleFormat = format;
        profile.window.statusFormat = "status %n";

        const QDir folder(liveFolders.filePath(QString("caption-") + QTest::currentDataTag()));
        QVERIFY(liveFolders.isValid() && folder.mkpath("."));
        const bool literal = format.startsWith("%p");
        const auto left = folder.filePath(literal ? "a%1.png" : "a.png");
        const auto right = folder.filePath("b.png");
        QVERIFY(QFile::copy(page(1), left));
        QVERIFY(QFile::copy(page(2), right));
        QVERIFY(pages->loadVolume(folder.path()));
        QCOMPARE(pages->currentPageCount(), 2);
        const auto suffix = " - " + qApp->applicationName();
        if (literal) {
            QCOMPARE(window->windowTitle(), "a%1.png %x %" + suffix);
        } else if (format.contains("%Q")) {
            const auto paths = (rtl ? right : left) + " | " + (rtl ? left : right);
            QCOMPARE(window->windowTitle(), "1-2/2 " + QDir::toNativeSeparators(paths) + suffix);
        } else {
            QCOMPARE(window->windowTitle(), "title 1-2/2" + suffix);
            status->trigger();
            QCOMPARE(window->windowTitle(), "status 1-2/2" + suffix);
            QVERIFY(pages->selectPage(1));
            QCOMPARE(window->windowTitle(), "status 2/2" + suffix);
            status->trigger();
            QCOMPARE(window->windowTitle(), "title 2/2" + suffix);
        }
    }

    void spreadNavigation()
    {
        auto *pages = window->findChild<PageManager *>();
        auto *slider = window->findChild<QSlider *>("pageSlider");
        auto *label = window->findChild<QLabel *>("pageLabel");
        QVERIFY(pages && slider && label);
        const bool dual = qApp->profile().view.dual;
        const bool cover = qApp->profile().view.coverAlone;
        const bool disabled = qApp->profile().files.disableHistory;
        const auto restore = qScopeGuard([&] {
            qApp->profile().view.dual = dual;
            qApp->profile().view.coverAlone = cover;
            qApp->profile().files.disableHistory = disabled;
        });
        qApp->profile().files.disableHistory = true;
        qApp->profile().view.dual = true;
        qApp->profile().view.coverAlone = false;
        const QDir directory(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && directory.mkpath("."));
        for (int i = 0; i < 6; ++i)
            QVERIFY(QFile::copy(page(i), directory.filePath(QString::number(i) + ".png")));
        QVERIFY(pages->loadVolume(directory.path()));
        QCOMPARE(pages->currentPageCount(), 2);
        QCOMPARE(slider->maximum(), 5);
        QVERIFY(!pages->prevPage());
        QVERIFY(pages->nextPage());
        QCOMPARE(pages->currentPage(), 2);
        pages->nextOnlyOnePage();
        QCOMPARE(pages->currentPage(), 3);
        QCOMPARE(slider->maximum(), 6);
        pages->prevOnlyOnePage();
        QCOMPARE(pages->currentPage(), 2);
        QVERIFY(pages->prevPage());
        QCOMPARE(pages->currentPage(), 0);
        pages->fastForwardPage();
        QCOMPARE(pages->currentPage(), 5);
        pages->fastBackwardPage();
        QCOMPARE(pages->currentPage(), 0);
        qApp->profile().view.coverAlone = true;
        pages->firstPage();
        QCOMPARE(pages->currentPageCount(), 1);
        QVERIFY(pages->nextPage());
        QCOMPARE(pages->currentPage(), 1);

        // A two-page spread at the end used to leave the read cursor
        // on the last page even after returning to single-page mode.
        pages->selectPage(4);
        QCOMPARE(pages->currentPageCount(), 2);
        QCOMPARE(label->text(), QString("(5-6/6)"));
        qApp->profile().view.dual = false;
        pages->reloadCurrentPage();
        QCOMPARE(label->text(), QString("(5/6)"));
        QCOMPARE(slider->maximum(), 6);
        QCOMPARE(pages->currentPageCount(), 1);
        QVERIFY(pages->nextPage());
        QCOMPARE(pages->currentPage(), 5);
        QVERIFY(!pages->nextPage());
    }

    void volumeBoundaryActions()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        const QDir root(liveFolders.filePath(QTest::currentTestFunction()));
        for (const auto &name : {"A", "B", "C", "D"})
            QVERIFY(root.mkpath(name));
        for (int i = 0; i < 3; ++i) {
            const QDir volume(root.filePath(QString(QChar('A' + i))));
            QVERIFY(QFile::copy(page(i * 2), volume.filePath("first.png")));
            QVERIFY(QFile::copy(page(i * 2 + 1), volume.filePath("second.png")));
        }
        QVERIFY(pages->loadVolume(root.filePath("A")));
        action("actionNextPageOrVolume")->trigger();
        QTRY_COMPARE(center(), pageColor(1));
        action("actionNextPageOrVolume")->trigger();
        QTRY_COMPARE(center(), pageColor(2));
        action("actionPrevPageOrVolume")->trigger();
        QTRY_COMPARE(center(), pageColor(1));
        action("actionNextVolume")->trigger();
        QTRY_COMPARE(center(), pageColor(2));
        action("actionPrevVolume")->trigger();
        QTRY_COMPARE(center(), pageColor(0));

        QVERIFY(root.mkpath("AA"));
        QVERIFY(QFile::copy(page(7), root.filePath("AA/inserted.png")));
        action("actionNextVolume")->trigger();
        QCOMPARE(pages->currentPageName(), QString("inserted.png"));
        QTRY_COMPARE(center(), pageColor(7));
    }

    void progressAfterJump()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        const auto key = QFileInfo(page(0)).absolutePath();
        QVERIFY(pages->loadVolume(key + "::01.png"));
        pages->selectPage(8);
        QTRY_COMPARE(center(), pageColor(8));
        auto *books = qApp->bookshelfManager();
        QCOMPARE(books->at(key).CurrenPage, QString("08.png"));
        pages->nextOnlyOnePage();
        QCOMPARE(books->at(key).Current, 9);
        pages->prevOnlyOnePage();
        QCOMPARE(books->at(key).Current, 8);
        pages->lastPage();
        QVERIFY(books->at(key).Completed);
        QCOMPARE(books->at(key).Current, 0);
        pages->firstPage();
        QVERIFY(!books->at(key).Completed);
    }

    void supersededOpen()
    {
        // A cache hit must take precedence over a previous open whose
        // result is still waiting for delivery on the UI thread.
        QVERIFY(QDir().mkpath("fixtures/other"));
        const auto other = root() + "/fixtures/other/late.png";
        QVERIFY(QFile::copy(page(7), other));
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        QSignalSpy changes(manager, &PageManager::volumeChanged);
        window->loadVolume(other);
        window->loadVolume(page(4));
        QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
        QCoreApplication::processEvents();
        QCOMPARE(changes.size(), 1);
        QCOMPARE(manager->currentPage(), 4);
        QCOMPARE(center(), pageColor(4));
        QVERIFY(window->windowTitle().contains(QFileInfo(page(4)).fileName()));
    }

    void liveFolderEdits()
    {
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && dir.mkpath("."));
        const auto first = dir.filePath("b.png");
        const auto second = dir.filePath("c.png");
        QVERIFY(QFile::copy(page(1), first));
        QVERIFY(QFile::copy(page(2), second));
        window->loadVolume(first);
        QTRY_COMPARE(center(), pageColor(1));

        // Overwrite the displayed file in place, then replace a prefetched
        // neighbor using the temporary-file-and-rename pattern editors use.
        QFile changed(page(3));
        QVERIFY(changed.open(QIODevice::ReadOnly));
        QVERIFY(writeBytes(first, changed.readAll()));
        QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(3), 2500);
        QSaveFile replacement(second);
        QVERIFY(replacement.open(QIODevice::WriteOnly));
        QVERIFY(QImage(page(4)).save(&replacement, "PNG"));
        QVERIFY(replacement.commit());
        QVERIFY(manager->nextPage());
        QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(4), 2500);
        QCOMPARE(manager->currentPageName(), QString("c.png"));
    }

    void liveFolderMembership()
    {
        auto *manager = window->findChild<PageManager *>();
        auto *slider = window->findChild<QSlider *>("pageSlider");
        QVERIFY(manager && slider);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && dir.mkpath("."));
        const auto first = dir.filePath("1.png");
        const auto middle = dir.filePath("2.png");
        const auto last = dir.filePath("10.png");
        QVERIFY(QFile::copy(page(2), middle));
        QVERIFY(manager->loadVolume(dir.path()));
        QTRY_COMPARE(center(), pageColor(2));
        QSignalSpy cleared(manager, &PageManager::pagesCleared);
        QVERIFY(QFile::copy(page(1), first));
        QVERIFY(QFile::copy(page(10), last));
        QTRY_COMPARE_WITH_TIMEOUT(manager->size(), 3, 2500);
        QCOMPARE(manager->currentPage(), 1);
        QCOMPARE(manager->currentPageName(), QString("2.png"));
        QCOMPARE(slider->value(), 2);
        QCOMPARE(slider->maximum(), 3);
        QCOMPARE(cleared.size(), 0); // Keep the frame and pan position.
        QCOMPARE(center(), pageColor(2));

        // Moving the current file away selects the next surviving file.
        QVERIFY(QDir(dir.path()).mkdir("out"));
        QVERIFY(QFile::rename(middle, dir.filePath("out/2.png")));
        QTRY_COMPARE_WITH_TIMEOUT(manager->size(), 2, 2500);
        QTRY_COMPARE(center(), pageColor(10));
        QVERIFY(QFile::remove(last));
        QTRY_COMPARE(center(), pageColor(1));
        QVERIFY(QFile::remove(first));
        QTRY_COMPARE_WITH_TIMEOUT(manager->size(), 0, 2500);
        QCOMPARE(manager->currentPageCount(), 0);
        QVERIFY(manager->currentPagePath().isEmpty());
        QVERIFY(!manager->nextPage());
        QVERIFY(!manager->prevPage());
        QVERIFY(view->scene()->items().isEmpty());
        QVERIFY(QFile::copy(page(6), first));
        QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(6), 2500);
        QCOMPARE(manager->size(), 1);
        QCOMPARE(manager->currentPage(), 0);
    }

    void removedBeforeNotification()
    {
        const auto effect = qApp->profile().shader.effect;
        auto restore = qScopeGuard([&] { qApp->profile().shader.effect = effect; });
        qApp->profile().shader.effect = qvEnums::CpuLanczos4;
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && dir.mkpath("."));
        for (int i = 0; i < 20; ++i)
            QVERIFY(QFile::copy(page(i), dir.filePath(QFileInfo(page(i)).fileName())));
        QVERIFY(manager->loadVolume(dir.path()));
        QTRY_COMPARE(center(), pageColor(0));

        // Jump beyond prefetch before any directory notification can run.
        QVERIFY(QFile::remove(dir.filePath("14.png")));
        QElapsedTimer timer;
        timer.start();
        manager->selectPage(14);
        QVERIFY2(timer.elapsed() < 1500, "Missing file blocked navigation");
        QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(15), 2500);
        QTRY_COMPARE(manager->size(), 19);
        QCOMPARE(manager->currentPageName(), QString("15.png"));
        QVERIFY(QFile::remove(dir.filePath("16.png")));
        QVERIFY(manager->nextPage());
        QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(17), 2500);
        QCOMPARE(manager->currentPageName(), QString("17.png"));
    }

    void refreshedSpread()
    {
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        const auto dual = qApp->profile().view.dual;
        const auto firstAlone = qApp->profile().view.coverAlone;
        const auto split = qApp->profile().view.splitWide;
        auto restore = qScopeGuard([&] {
            qApp->profile().view.dual = dual;
            qApp->profile().view.coverAlone = firstAlone;
            qApp->profile().view.splitWide = split;
        });
        qApp->profile().view.dual = true;
        qApp->profile().view.coverAlone = false;
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && dir.mkpath("."));
        const auto first = dir.filePath("first.png");
        const auto second = dir.filePath("second.png");
        QVERIFY(QFile::copy(page(1), first));
        QVERIFY(manager->loadVolume(dir.path()));
        QCOMPARE(manager->currentPageCount(), 1);
        QVERIFY(QFile::copy(page(2), second));
        QTRY_COMPARE(manager->currentPageCount(), 2);
        QCOMPARE(manager->currentPageContent().last().path, QString("second.png"));
        QFile changed(page(3));
        QVERIFY(changed.open(QIODevice::ReadOnly));
        QVERIFY(writeBytes(second, changed.readAll()));
        QTRY_COMPARE(manager->currentPageContent().last().pixels.pixelColor(300, 450), pageColor(3));
        QVERIFY(QFile::remove(first));
        QVERIFY(QFile::remove(second));
        QTRY_COMPARE(manager->currentPageCount(), 0);
        qApp->profile().view.splitWide = true;
        action("actionNextPage")->trigger();
        action("actionPrevPage")->trigger();
        QCOMPARE(manager->currentPage(), 0);
        QVERIFY(QFile::copy(page(2), second));
        QTRY_COMPARE(manager->currentPageCount(), 1);
        QCOMPARE(manager->currentPage(), 0);
    }

    void liveNestedFolder()
    {
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        const auto recursive = qApp->profile().files.recursive;
        const auto order = qApp->profile().files.order;
        auto restore = qScopeGuard([&] {
            qApp->profile().files.recursive = recursive;
            qApp->profile().files.order = order;
        });
        qApp->profile().files.recursive = true;
        qApp->profile().files.order = qvEnums::SortByFileNameDescending;
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && dir.mkpath("."));
        QVERIFY(QDir(dir.path()).mkpath("sub/empty"));
        QVERIFY(QFile::copy(page(0), dir.filePath("0.png")));
        QVERIFY(manager->loadVolume(dir.path()));
        QCOMPARE(manager->size(), 1);
        QVERIFY(QFile::copy(page(1), dir.filePath("sub/empty/1.png")));
        QTRY_COMPARE(manager->size(), 2);
        QCOMPARE(manager->currentPage(), 1);
        manager->firstPage();
        QTRY_COMPARE(center(), pageColor(1));
        QVERIFY(QDir(dir.path()).mkdir("new"));
        QVERIFY(QFile::copy(page(2), dir.filePath("new/2.png")));
        QTRY_COMPARE(manager->size(), 3);
        QVERIFY(QFile::remove(dir.filePath("sub/empty/1.png")));
        QTRY_COMPARE(manager->size(), 2);
        QTRY_COMPARE(center(), pageColor(2));
    }

    void openNewFileWithoutWaiting()
    {
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && dir.mkpath("."));
        QVERIFY(QFile::copy(page(0), dir.filePath("0.png")));
        QVERIFY(manager->loadVolume(dir.path()));
        QTRY_COMPARE(center(), pageColor(0));
        const auto added = dir.filePath("new.png");
        QVERIFY(QFile::copy(page(9), added));
        window->loadVolume(added);
        QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(9), 1500);
        QCOMPARE(manager->currentPageName(), QString("new.png"));
        QCOMPARE(manager->size(), 2);
    }

    void partialAndRepeatedWrites()
    {
        const auto effect = qApp->profile().shader.effect;
        auto restore = qScopeGuard([&] { qApp->profile().shader.effect = effect; });
        qApp->profile().shader.effect = qvEnums::CpuLanczos4;
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && dir.mkpath("."));
        const auto target = dir.filePath("one.png");
        QVERIFY(QFile::copy(page(0), target));
        QVERIFY(manager->loadVolume(dir.path()));
        QTRY_COMPARE(center(), pageColor(0));
        QTest::qWait(250); // Let the initial catch-up scan finish.
        QVERIFY(writeBytes(target, {}));
        QTest::qWait(350);
        QCOMPARE(center(), pageColor(0)); // Keep the last good frame during a save.
        for (int i = 1; i <= 3; ++i) {
            QSaveFile save(target);
            QVERIFY(save.open(QIODevice::WriteOnly));
            QVERIFY(QImage(page(i)).save(&save, "PNG"));
            // Rotate the empty file while the viewer retries the partial read.
            // MoveFileEx cannot overwrite an open destination on Windows.
            if (i == 1)
                QVERIFY(QFile::rename(target, dir.filePath("empty.bak")));
            QVERIFY2(save.commit(), qPrintable(save.errorString()));
            QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(i), 2500);
        }
        QFile changed(page(4));
        QVERIFY(changed.open(QIODevice::ReadOnly));
        QVERIFY(writeBytes(target, changed.readAll()));
        QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(4), 2500);

        // Permanently broken data must stop retrying and still recover on a later save.
        QVERIFY(writeBytes(target, {}));
        QTRY_VERIFY_WITH_TIMEOUT(manager->currentPageCount() == 1
                                 && manager->currentPageContent().first().pixels.isNull(), 3500);
        QSignalSpy reloaded(manager, &PageManager::readyForPaint);
        QTest::qWait(350);
        QCOMPARE(reloaded.size(), 0);
        QVERIFY(changed.seek(0));
        QVERIFY(writeBytes(target, changed.readAll()));
        QTRY_COMPARE_WITH_TIMEOUT(center(), pageColor(4), 2500);
    }

    void liveSizeOrder()
    {
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        const auto order = qApp->profile().files.order;
        auto restore = qScopeGuard([&] { qApp->profile().files.order = order; });
        qApp->profile().files.order = qvEnums::SortByFileSize;
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && dir.mkpath("."));
        QFile source(page(1));
        QVERIFY(source.open(QIODevice::ReadOnly));
        const auto bytes = source.readAll();
        const auto other = dir.filePath("other.png");
        QVERIFY(writeBytes(other, bytes + QByteArray(100, ' ')));
        QVERIFY(writeBytes(dir.filePath("selected.png"), bytes + QByteArray(50, ' ')));
        QVERIFY(manager->loadVolume(dir.path()));
        QCOMPARE(manager->currentPageName(), QString("selected.png"));
        QCOMPARE(manager->currentPage(), 0);
        QTest::qWait(250);
        // An in-place save of a non-visible neighbor can change the order.
        QVERIFY(writeBytes(other, bytes));
        QTRY_COMPARE_WITH_TIMEOUT(manager->currentPage(), 1, 3500);
        QCOMPARE(manager->currentPageName(), QString("selected.png"));
    }

    void bulkMoveAndSwitch()
    {
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && dir.mkpath("."));
        QDir root(dir.path());
        QVERIFY(root.mkdir("out"));
        for (int i = 0; i < 80; ++i)
            QVERIFY(QFile::copy(page(i % 20), root.filePath(QString::number(i) + ".png")));
        QVERIFY(manager->loadVolume(dir.path()));
        QCOMPARE(manager->size(), 80);
        manager->lastPage();
        for (int i = 5; i < 79; ++i) {
            const auto name = QString::number(i) + ".png";
            QVERIFY(root.rename(name, "out/" + name));
        }
        QVERIFY(manager->prevPage());
        QTRY_COMPARE_WITH_TIMEOUT(manager->size(), 6, 2500);
        QTRY_COMPARE(center(), pageColor(4));
        QVERIFY(root.remove("4.png"));
        QTRY_COMPARE(center(), pageColor(19));
        QCOMPARE(manager->currentPageName(), QString("79.png"));
        QVERIFY(manager->loadVolume(root.filePath("out")));
        QCOMPARE(manager->size(), 74);
        QVERIFY(root.remove("out/5.png"));
        QVERIFY(manager->loadVolume(dir.path()));
        QTest::qWait(300);
        QCOMPARE(manager->size(), 5);
        QCOMPARE(manager->currentPageName(), QString("79.png"));
        QTRY_COMPARE(center(), pageColor(19));
    }

    void fillEmptyFolder()
    {
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(liveFolders.isValid() && dir.mkpath("."));
        QVERIFY(!manager->loadVolume(dir.path()));
        QCOMPARE(manager->currentPageCount(), 0);

        // Use copies only. A supplied JPEG XL workload can exercise the
        // same transitions with full-size photos instead of test patterns.
        QStringList files{page(1), page(2)};
        const auto extra = qEnvironmentVariable("QV_WORKLOAD");
        if (!extra.isEmpty()) {
            const auto samples = QDir(extra).entryInfoList({"*.jxl"}, QDir::Files, QDir::Name);
            if (samples.size() >= 2)
                files = {samples[0].absoluteFilePath(), samples[1].absoluteFilePath()};
        }
        const auto target = dir.filePath("first." + QFileInfo(files.first()).suffix());
        qint64 oldKey = 0;
        for (const auto &name : files) {
            QFile source(name);
            QVERIFY(source.open(QIODevice::ReadOnly));
            QSaveFile save(target);
            QVERIFY(save.open(QIODevice::WriteOnly));
            QCOMPARE(save.write(source.readAll()), source.size());
            QVERIFY(save.commit());
            QTRY_VERIFY_WITH_TIMEOUT(manager->currentPageCount() == 1
                                     && !manager->currentPageContent().first().pixels.isNull()
                                     && manager->currentPageContent().first().pixels.cacheKey() != oldKey
                                     && manager->currentPageContent().first().fileBytes == size_t(source.size()), 8000);
            oldKey = manager->currentPageContent().first().pixels.cacheKey();
        }
        QVERIFY(QFile::remove(target));
        QTRY_COMPARE(manager->size(), 0);
        QVERIFY(view->scene()->items().isEmpty());
    }

    void copyDisplayedFile()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(dir.mkpath("."));
        const auto local = dir.filePath("写真 50% #1.png");
        QVERIFY(QFile::copy(page(4), local));
        QVERIFY(pages->loadVolume(dir.path()));
        QTRY_COMPARE(center(), pageColor(4));
        auto *clipboard = qApp->clipboard();
        view->setFocus();
        QTest::keyClick(view, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        const auto *mime = clipboard->mimeData();
        QVERIFY(mime && mime->hasUrls());
        QCOMPARE(mime->urls(), QList<QUrl>{QUrl::fromLocalFile(local)});
        QCOMPARE(mime->text(), QDir::toNativeSeparators(local));

        const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.cbz");
        QVERIFY(pages->loadVolume(src + "::chapter 1/page2.bmp"));
        action("actionCopyFile")->trigger();
        QCOMPARE(clipboard->text(), pages->currentPagePath());
        QVERIFY(!clipboard->mimeData()->hasUrls());
        const auto last = clipboard->text();
        QVERIFY(!pages->loadVolume(dir.filePath("missing")));
        action("actionCopyFile")->trigger();
        QCOMPARE(clipboard->text(), last);
    }

    void lockedAndRenamedPage()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(dir.mkpath("."));
        const auto src = dir.filePath("one.png");
        const auto other = dir.filePath("two.png");
        QVERIFY(QFile::copy(page(1), src));
        QVERIFY(QFile::copy(page(2), other));
        QVERIFY(pages->loadVolume(dir.path()));
        QTRY_COMPARE(center(), pageColor(1));
        {
            const auto native = QDir::toNativeSeparators(src).toStdWString();
            HANDLE held = CreateFileW(native.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                      nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            QVERIFY(held != INVALID_HANDLE_VALUE);
            const auto release = qScopeGuard([&] { CloseHandle(held); });
            const auto confirm = qApp->profile().files.confirmDelete;
            const auto restore = qScopeGuard([&] { qApp->profile().files.confirmDelete = confirm; });
            qApp->profile().files.confirmDelete = false;
            QObject context;
            bool warned = false;
            QTimer::singleShot(0, &context, [&] {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                    warned = box->text().contains("one.png");
                    box->accept();
                }
            });
            action("actionDeletePage")->trigger();
            QVERIFY(QFileInfo::exists(src));
            QCOMPARE(pages->currentPageName(), QString("one.png"));
            QVERIFY(warned);
        }
        RenameDialog dialog(window, dir.path(), "one.png");
        auto *box = dialog.findChild<QDialogButtonBox *>("buttonBox");
        QVERIFY(box);
        auto *accept = box->button(QDialogButtonBox::Ok);
        QVERIFY(accept);
        auto *name = dialog.findChild<QLineEdit *>("editFilename");
        QVERIFY(name);
        name->setText("two.png");
        accept->click();
        QVERIFY(dialog.result() != QDialog::Accepted);
        QVERIFY(QFileInfo::exists(src) && QFileInfo::exists(other));
        name->setText("新 50%.png");
        accept->click();
        QCOMPARE(dialog.result(), int(QDialog::Accepted));
        QVERIFY(!QFileInfo::exists(src));
        QVERIFY(pages->loadVolume(dir.filePath(dialog.newName())));
        QTRY_COMPARE(pages->currentPageName(), dialog.newName());
        QTRY_COMPARE(center(), pageColor(1));
    }

    void deleteLastPage()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(dir.mkpath("."));
        const auto first = dir.filePath("first.png");
        const auto last = dir.filePath("last.png");
        QVERIFY(QFile::copy(page(1), first));
        QVERIFY(QFile::copy(page(2), last));
        QVERIFY(pages->loadVolume(dir.path()));
        pages->lastPage();
        QTRY_COMPARE(center(), pageColor(2));
        const auto confirm = qApp->profile().files.confirmDelete;
        const auto restore = qScopeGuard([&] { qApp->profile().files.confirmDelete = confirm; });
        qApp->profile().files.confirmDelete = true;
        view->setFocus();
        // Exercise the real Delete prompt without touching the user's recycle bin.
        auto answer = [this](QMessageBox::StandardButton response) {
            QTimer::singleShot(0, window, [response] {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                    box->button(response)->click();
            });
        };
        QSignalSpy asked(action("actionRecyclePage"), &QAction::triggered);
        answer(QMessageBox::Cancel);
        QTest::keyClick(view, Qt::Key_Delete);
        QCOMPARE(asked.count(), 1);
        QVERIFY(QFileInfo::exists(last));
        for (const auto &name : {last, first}) {
            QCOMPARE(QDir::fromNativeSeparators(pages->currentPagePath()), name);
            answer(QMessageBox::Ok);
            QTest::keyClick(view, Qt::Key_Delete, Qt::ShiftModifier);
            QVERIFY(!QFileInfo::exists(name));
            QTRY_COMPARE(pages->size(), name == last ? 1 : 0);
            if (name == last)
                QTRY_COMPARE(center(), pageColor(1));
        }
        QCOMPARE(pages->currentPageCount(), 0);
        QVERIFY(view->scene()->items().isEmpty());
    }

    void folderPaneChanges()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(dir.mkpath("."));
        for (int i = 1; i <= 3; ++i)
            QVERIFY(QFile::copy(page(i), dir.filePath(QString::number(i) + ".png")));
        QVERIFY(pages->loadVolume(dir.path()));
        window->createFolderWindow(true, dir.path());
        const auto close = qScopeGuard([&] { window->closeAllDockedWindow(); });
        auto *folder = window->findChild<FolderWindow *>();
        QVERIFY(folder);
        auto *tree = folder->findChild<QTreeView *>("folderView");
        QVERIFY(tree);
        auto *model = tree->model();
        QCOMPARE(model->rowCount(), 3);
        tree->setCurrentIndex(model->index(2, 0));
        QTRY_COMPARE(center(), pageColor(3));
        QVERIFY(QFile::remove(dir.filePath("1.png")));
        QTRY_COMPARE(pages->size(), 2);
        QTRY_COMPARE(center(), pageColor(3));
        QTRY_COMPARE(model->rowCount(), 2);
        QCOMPARE(tree->currentIndex().data().toString(), QString("3.png"));
        QVERIFY(QFile::copy(page(4), dir.filePath("4.png")));
        QTRY_COMPARE(model->rowCount(), 3);
        QTRY_COMPARE(pages->size(), 3);
        QCOMPARE(model->index(2, 0).data().toString(), QString("4.png"));
        auto *byDate = folder->findChild<QAction *>("actionOrderByUpdatedAt");
        QVERIFY(byDate);
        const auto restoreOrder = qScopeGuard([&] { qApp->profile().folder.order = qvEnums::OrderByName; });
        byDate->trigger();
        QCOMPARE(qApp->profile().folder.order, qvEnums::OrderByUpdatedAt);
        QCOMPARE(model->rowCount(), 3);
        QVERIFY(!model->index(-1, 0).isValid());
        QVERIFY(!model->index(3, 0).isValid());
        QVERIFY(!model->index(0, 0, model->index(0, 0)).isValid());
        QSignalSpy opens(folder, &FolderWindow::openVolume);
        tree->setCurrentIndex({});
        folder->on_currentItem_triggered();
        QCOMPARE(opens.size(), 0);

        const bool random = qApp->profile().slideshow.random;
        qApp->profile().slideshow.random = true;
        pages->onSlideShowStarted();
        const auto stop = qScopeGuard([&] {
            pages->onSlideShowStopped();
            qApp->profile().slideshow.random = random;
        });
        const auto removed = pages->currentPageName();
        QVERIFY(QFile::remove(dir.filePath(removed)));
        QTRY_COMPARE(pages->size(), 2);
        QTRY_COMPARE(model->rowCount(), 2);
        pages->firstPage();
        QVERIFY(pages->currentPageName() != removed);
        QVERIFY(pages->nextPage());
        QVERIFY(pages->currentPageName() != removed);
    }

    void archiveNavigation_data()
    {
        QTest::addColumn<QString>("archive");
        QTest::newRow("zip") << "pages.cbz";
        QTest::newRow("solid") << "pages.7z";
    }

    void archiveNavigation()
    {
        QFETCH(QString, archive);
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath(archive);
        // Twelve nested, numbered 24-bit BMPs, increasing in size and decreasing
        // in date. Pages use the same solid colors as the folder fixtures.
        const auto path = liveFolders.filePath("本 " + archive);
        QVERIFY(QFile::copy(src, path));
        const auto firstAlone = qApp->profile().view.coverAlone;
        const auto restore = qScopeGuard([&] {
            qApp->profile().view.coverAlone = firstAlone;
            if (qApp->profile().view.dual)
                action("actionDualView")->trigger();
            if (window->isFullScreen())
                action("actionFullscreen")->trigger();
        });
        qApp->profile().view.coverAlone = false;
        QVERIFY(manager->loadVolume(path));
        QCOMPARE(manager->size(), 12);
        manager->sort(qvEnums::SortByFileName);
        QTRY_COMPARE(center(), pageColor(1));
        action("actionFullscreen")->trigger();
        QTRY_VERIFY(window->isFullScreen());
        view->setFocus();
        QTest::keyClick(view, Qt::Key_Y);
        for (int first = 1; first <= 9; first += 2) {
            if (first > 1)
                QTest::keyClick(view, Qt::Key_Space);
            QTRY_COMPARE(manager->currentPageCount(), 2);
            const auto &spread = manager->currentPageContent();
            QCOMPARE(spread.first().pixels.pixelColor(0, 0), pageColor(first));
            QCOMPARE(spread.last().pixels.pixelColor(0, 0), pageColor(first + 1));
        }
        QTest::keyClick(view, Qt::Key_Y);
        QTRY_COMPARE(manager->currentPageCount(), 1);
        QTRY_COMPARE(center(), pageColor(9));
        if (archive.endsWith(".cbz") && qEnvironmentVariableIsSet("QV_TEST_IDLE_ARCHIVE"))
            QTest::qWait(6000);
        for (int i = 8; i > 0; --i) {
            action("actionPrevPage")->trigger();
            QTRY_COMPARE(center(), pageColor(i));
        }
        manager->sort(qvEnums::SortByFileNameDescending);
        QTRY_COMPARE(center(), pageColor(12));
        manager->sort(qvEnums::SortByFileSize);
        QTRY_COMPARE(center(), pageColor(1));
        manager->sort(qvEnums::SortByModifiedTime);
        QTRY_COMPARE(center(), pageColor(12));
        QVERIFY(manager->loadVolume(path + "::chapter 1/page5.bmp"));
        QCOMPARE(manager->currentPageName(), QString("chapter 1/page5.bmp"));
        QTRY_COMPARE(center(), pageColor(5));
    }

    void rarAndCompressedBooks()
    {
        const QDir fixtures(qEnvironmentVariable("QV_TEST_ARCHIVES"));
        if (!fixtures.exists("書籍.cbr"))
            QSKIP("Set QV_TEST_ARCHIVES for the archive corpus");
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(dir.mkpath("."));
        auto *catalogs = window->findChild<ThumbnailManager *>();
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(catalogs && pages);
        const QImage original(fixtures.filePath("test.jpg"));
        QVERIFY(!original.isNull());
        const auto middle = original.rect().center();
        const QStringList books{"書籍.cbr", "Rar.solid.rar", "Rar5.solid.rar", "image.tar.gz",
                                "image.tar.bz2", "image.tar.xz", "image.cab"};
        for (const auto &name : books) {
            const auto path = dir.filePath(name);
            QVERIFY(QFile::copy(fixtures.filePath(name), path));
            QVERIFY2(pages->loadVolume(path), qPrintable(name));
            QCOMPARE(pages->size(), 1);
            QTRY_VERIFY(!pages->currentPageContent().isEmpty());
            QTRY_COMPARE(pages->currentPageContent().first().pixels.size(), original.size());
            QCOMPARE(pages->currentPageContent().first().pixels.pixelColor(middle), original.pixelColor(middle));
        }
        CatalogRecord request{};
        request.name = "Book covers";
        request.path = dir.path();
        auto *job = indexCatalog(catalogs, request);
        QVERIFY(job);
        QVERIFY(job->future().resultCount() == 1 && job->result().created);
        QStringList covers;
        for (const auto &volume : catalogs->volumes()) {
            const auto path = QDir::fromNativeSeparators(volume.path);
            if (QFileInfo(path).absolutePath() == dir.absolutePath() && !QImage::fromData(volume.thumbnail).isNull())
                covers.append(QFileInfo(path).fileName());
        }
        for (const auto &name : books)
            QVERIFY2(covers.contains(name), qPrintable(name));
    }

    void archiveCatalog()
    {
        auto *catalogs = window->findChild<ThumbnailManager *>();
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(catalogs && pages);
        const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.7z");
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(dir.mkpath("."));
        const auto book = dir.filePath("book.7z");
        QVERIFY(QFile::copy(src, book));
        QVERIFY(writeBytes(dir.filePath("broken.7z"), "not an archive"));
        CatalogRecord request{};
        request.name = "Archives";
        request.path = dir.path();
        auto *job = indexCatalog(catalogs, request);
        QVERIFY(job);
        const auto result = job->future().results();
        QCOMPARE(result.size(), 1);
        QVERIFY(result.first().created);
        bool hasCover = false;
        for (const auto &volume : catalogs->volumes()) {
            if (QDir::fromNativeSeparators(volume.path) == book)
                hasCover = !QImage::fromData(volume.thumbnail).isNull();
        }
        QVERIFY(hasCover);

        window->createFolderWindow(true, dir.path());
        const auto close = qScopeGuard([&] { window->closeAllDockedWindow(); });
        auto *folder = window->findChild<FolderWindow *>();
        QVERIFY(folder);
        auto *tree = folder->findChild<QTreeView *>("folderView");
        QVERIFY(tree);
        auto *model = tree->model();
        QCOMPARE(model->rowCount(), 2);
        for (int row = 0; row < 2; ++row) {
            const auto idx = model->index(row, 0);
            if (idx.data().toString().contains("book.7z")) {
                folder->on_itemSingleClicked(idx);
                QTRY_COMPARE(pages->size(), 12);
                QTRY_COMPARE(center(), pageColor(1));
                return;
            }
        }
        QFAIL("Archive missing from the folder pane");
    }

    void mismatchedExtension_data()
    {
        QTest::addColumn<QString>("format");
        for (auto format : {"png", "tiff", "webp", "gif", "unknown"})
            QTest::newRow(format) << QString::fromLatin1(format);
    }

    void mismatchedExtension()
    {
        QFETCH(QString, format);
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        QDir dir(liveFolders.filePath("as-jpg-" + format));
        QVERIFY(dir.mkpath("."));
        const auto first = dir.filePath("1.jpg");
        if (format == "unknown")
            QVERIFY(writeBytes(first, "unsupported video"));
        else if (format == "gif")
            QVERIFY(QFile::copy("fixtures/animation/cycle.gif", first));
        else
            QVERIFY(QFile::copy(QString("fixtures/formats/絵-%1.%1").arg(format), first));
        QVERIFY(QFile::copy(page(2), dir.filePath("2.png")));
        QVERIFY(pages->loadVolume(dir.path()));
        auto &content = pages->currentPageContent().first();
        if (format == "unknown") {
            QVERIFY(content.pixels.isNull());
        } else if (format == "gif") {
            QVERIFY(!content.animation.isNull());
            QCOMPARE(content.pixels.size(), QSize(2, 2));
            QTRY_VERIFY(content.animation.data()->currentFrameNumber() == 1);
        } else {
            QCOMPARE(content.pixels.size(), QSize(320, 480));
            const auto pixel = content.pixels.pixelColor(10, 10);
            QVERIFY(qAbs(pixel.red() - 48) <= 3);
        }
        QVERIFY(pages->nextPage());
        QTRY_COMPARE(center(), pageColor(2));
    }

    void cameraFields()
    {
        const auto data = taggedJpeg(1);
        easyexif::EXIFInfo info;
        QCOMPARE(info.parseFrom(reinterpret_cast<const uchar *>(data.constData()), data.size()), PARSE_EXIF_SUCCESS);
        QCOMPARE(info.BitsPerSample, 8);
        QCOMPARE(info.SubjectDistance, 2.5);
        QCOMPARE(info.FocalLengthIn35mm, 50);
        QCOMPARE(info.ShutterSpeedValue, 7.0);
        QCOMPARE(info.ExposureBiasValue, -1.0 / 3);
    }

    void cameraOrientation_data()
    {
        QTest::addColumn<int>("orientation");
        QTest::addColumn<QByteArray>("order");
        int tag = 0;
        for (auto order : {"0123", "1032", "3210", "2301", "0213", "2031", "3120", "1302"})
            QTest::newRow(order) << ++tag << QByteArray(order);
    }

    void cameraOrientation()
    {
        QFETCH(int, orientation);
        QFETCH(QByteArray, order);
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        QDir dir(liveFolders.filePath(QString("orientation-%1").arg(orientation)));
        QVERIFY(dir.mkpath("."));
        QVERIFY(writeBytes(dir.filePath("camera.jpg"), taggedJpeg(orientation)));
        QVERIFY(pages->loadVolume(dir.path()));
        const auto &metadata = pages->currentPageContent().first().exif();
        QCOMPARE(metadata.Orientation, orientation);
        QVERIFY(!view->pages().empty());
        QCOMPARE(&view->pages().front().image().exif(), &metadata);
        QCoreApplication::processEvents();
        const auto items = view->scene()->items();
        QVERIFY(!items.isEmpty());
        const QRect rect = view->mapFromScene(items.last()->sceneBoundingRect()).boundingRect();
        QCOMPARE(rect.width() < rect.height(), orientation >= 5);
        const auto painted = view->viewport()->grab().toImage();
        const QColor colors[] = {Qt::red, Qt::green, Qt::blue, Qt::yellow};
        for (int i = 0; i < 4; ++i) {
            const QPoint point = rect.topLeft() + QPoint((1 + 2 * (i % 2)) * rect.width() / 4,
                                                         (1 + 2 * (i / 2)) * rect.height() / 4);
            QVERIFY(painted.rect().contains(point));
            const auto pixel = painted.pixelColor(point);
            const auto expected = colors[order.at(i) - '0'];
            QVERIFY2(qAbs(pixel.red() - expected.red()) < 8 && qAbs(pixel.green() - expected.green()) < 8
                     && qAbs(pixel.blue() - expected.blue()) < 8, qPrintable(pixel.name()));
        }
    }

    void exifWithoutDimensions()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(dir.mkpath("."));
        QVERIFY(writeBytes(dir.filePath("photo.jfif"), taggedJpeg(3, false)));
        QVERIFY(pages->loadVolume(dir.path()));
        auto *open = action("actionOpenExif");
        open->trigger();
        QPointer<QWidget> panel = window->findChild<QWidget *>("ExifDialog");
        QVERIFY(panel);
        const auto close = qScopeGuard([&] { if (panel) panel->close(); });
        const auto &info = pages->currentPageContent().first().exif();
        QCOMPARE(info.ImageWidth, 96u);
        QCOMPARE(info.ImageHeight, 64u);
        QCOMPARE(info.Orientation, 3);
    }

    void shortcutGroups()
    {
        auto &bindings = window->shortcuts();
        const auto &groups = bindings.keys.nameByGroups();
        // Both configuration dialogs should offer one row per action.
        QCOMPARE(groups.size(), bindings.keys.actions().size());
        QCOMPARE(bindings.mouse.nameByGroups(), groups);
        const auto names = groups.values();
        for (auto *item : std::as_const(bindings.keys.actions()))
            QCOMPARE(names.count(item->objectName()), 1);
    }

    void scrollingShortcuts()
    {
        auto &keys = window->shortcuts().keys;
        auto saved(keys);
        auto *rotate = action("actionRotate");
        const auto restore = qScopeGuard([&] {
            keys = saved;
            window->resetShortcutKeys();
        });
        const QKeySequence alternate("Ctrl+Shift+R");
        keys.updateKey("actionRotate", QKeySequence("Left, Right, Ctrl+Shift+R"));
        window->onScrollModeChanged(true);
        QCOMPARE(rotate->shortcuts(), QList<QKeySequence>{alternate});
        window->onScrollModeChanged(false);
        QCOMPARE(rotate->shortcuts().size(), 3);
    }

    void exifShortcut()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        auto *open = action("actionOpenExif");
        auto &keys = window->shortcuts().keys;
        const auto previous = keys.getKey("actionOpenExif");
        const auto restore = qScopeGuard([&] {
            if (window->isFullScreen())
                action("actionFullscreen")->trigger();
            window->closeAllDockedWindow();
            keys.updateKey("actionOpenExif", previous);
            window->resetShortcutKeys();
        });
        keys.updateKey("actionOpenExif", QKeySequence("Ctrl+E"));
        window->resetShortcutKeys();
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(dir.mkpath("."));
        const QString file = "camera & photo.jpg";
        QVERIFY(writeBytes(dir.filePath(file), taggedJpeg(3, false)));
        QVERIFY(QFile::copy(page(1), dir.filePath("plain.png")));
        QVERIFY(pages->loadVolume(dir.path()));
        window->createFolderWindow(true, dir.path());
        auto *tree = window->findChild<QTreeView *>("folderView");
        QVERIFY(tree);
        tree->setFocus();
        QVERIFY(tree->hasFocus());
        QTest::keyClick(window->windowHandle(), Qt::Key_E, Qt::ControlModifier);
        QPointer<QWidget> panel = window->findChild<QWidget *>("ExifDialog");
        QVERIFY(panel);
        QTRY_VERIFY(panel->isVisible() && open->isChecked());
        auto *copy = panel->findChild<QPushButton *>("btnClipboard");
        QVERIFY(copy);
        copy->click();
        QVERIFY(qApp->clipboard()->text().contains(file));
        pages->nextPage();
        QTRY_COMPARE(center(), pageColor(1));
        QVERIFY(!copy->isEnabled());
        pages->prevPage();
        QVERIFY(copy->isEnabled());

        view->setFocus();
        QTest::keyClick(view, Qt::Key_E, Qt::ControlModifier);
        QTRY_VERIFY(!panel);
        QVERIFY(!open->isChecked());
        action("actionFullscreen")->trigger();
        QTRY_VERIFY(window->isFullScreen());
        view->setFocus();
        QTest::keyClick(view, Qt::Key_E, Qt::ControlModifier);
        panel = window->findChild<QWidget *>("ExifDialog");
        QVERIFY(panel);
        QTRY_VERIFY(panel->isVisible() && open->isChecked());
        panel->close();
        QTRY_VERIFY(!panel);
        pages->nextPage();
        open->trigger();
        QVERIFY(!open->isChecked());
    }

    void catalogTitle()
    {
        const auto empty = CatalogTitle::parse({});
        QVERIFY(empty.name.isEmpty() && empty.tags.isEmpty());
        const auto title = CatalogTitle::parse(u"  [絵] Chapter #7 (2024) (Color)  ");
        QCOMPARE(title.name, QString("[絵] Chapter #7"));
        QCOMPARE(title.tags.size(), 3);
        QCOMPARE(title.tags.first().name, QString("絵"));
        QCOMPARE(title.tags.first().kind, TagKind::Publisher);
        QCOMPARE(title.tags.at(1).name, QString("2024"));
        QCOMPARE(title.tags.last().name, QString("Color"));
        QCOMPARE(title.tags.last().kind, TagKind::Label);
    }

    void catalogScan()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QDir root(directory.path());
        QVERIFY(root.mkpath("book 10"));
        QVERIFY(root.mkpath("book 2"));
        QVERIFY(writeBytes(root.filePath("00.jpg"), "incomplete"));
        QVERIFY(QFile::copy(page(1), root.filePath("01.png")));
        QVERIFY(QFile::copy(page(2), root.filePath("02.png")));
        QVERIFY(QFile::copy(qEnvironmentVariable("QV_TEST_ZIP"), root.filePath("archive.zip")));

        const auto scan = VolumeScan::read(root.path(), volumeOptions());
        QCOMPARE(scan.children, QStringList({"book 2", "book 10", "archive.zip"}));
        QCOMPARE(scan.cover.filename, QString("01.png"));
        QCOMPARE(scan.cover.imageSize, QImageReader(page(1)).size());
        const auto thumbnail = QImage::fromData(scan.cover.jpeg);
        QVERIFY(!thumbnail.isNull());
        QCOMPARE(thumbnail.size(), scan.cover.thumbnailSize);
        QCOMPARE(thumbnail.width(), 96);
    }

    void catalogBatchSnapshots()
    {
        QTemporaryDir rootDir;
        QVERIFY(rootDir.isValid());
        const QDir root(rootDir.path());
        const QString first = "[Studio(Mai)] 空 (Travel)";
        const QString last = "# [Daily] [Press(Sam)] Part 2 (Digital)";
        QVERIFY(root.mkpath(first));
        QVERIFY(root.mkpath(last));
        auto request = [&](const QString &name) {
            CatalogRecord record{};
            record.name = name;
            record.path = root.filePath(name);
            return record;
        };
        ThumbnailManager manager(nullptr, root.filePath("catalog.db"));
        QVERIFY(manager.volumes().isEmpty());
        auto *job = manager.idleCatalogWatcher();
        QVERIFY(job);
        QSignalSpy created(&manager, &ThumbnailManager::catalogCreated);
        QSignalSpy finished(job, &QFutureWatcherBase::finished);
        QCOMPARE(manager.createCatalogAsync({request(first), request("missing"), request(last)}, volumeOptions()), job);
        manager.volumes(); // An intermediate snapshot must not mask either commit.
        QVERIFY(!finished.isEmpty() || finished.wait(15000));
        const auto batch = job->future().results();
        QCOMPARE(batch.size(), 3);
        QVERIFY(batch.at(0).created && !batch.at(1).created && batch.at(2).created);
        QCOMPARE(created.size(), 2);
        QCOMPARE(job->progressValue(), job->progressMaximum());
        const auto snapshot = manager.volumes();
        QCOMPARE(snapshot.size(), 2);
        QMap<QString, QString> titles;
        QMap<QString, int> tags;
        for (const auto &volume : snapshot) {
            titles.insert(volume.fileName, volume.title);
            for (const auto &tag : manager.tagsForVolume(volume.id))
                tags.insert(tag.name, static_cast<int>(tag.kind));
        }
        QCOMPARE(titles.value(first), QString("[Studio(Mai)] 空"));
        QCOMPARE(titles.value(last), QString("[Press(Sam)] Part 2"));
        const QMap<QString, int> expected{{"Studio", 2}, {"Mai", 3}, {"Studio(Mai)", 1}, {"Travel", 0},
                                          {"Daily", 0}, {"Press", 2}, {"Sam", 3}, {"Press(Sam)", 1}, {"Digital", 0}};
        QCOMPARE(tags, expected);
        QVERIFY(manager.deleteCatalog(batch.first().id));
        QCOMPARE(manager.volumes().size(), 1);
        QCOMPARE(snapshot.size(), 2);
        QVERIFY(manager.deleteAllCatalogs());
        QVERIFY(manager.volumes().isEmpty());
    }

    void catalogHierarchy()
    {
        auto *manager = window->findChild<ThumbnailManager *>();
        QVERIFY(manager);
        const auto initial = manager->volumes().size();
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(dir.mkpath("series/book (travel)"));
        QVERIFY(dir.mkpath("series/book2 (travel)"));
        QVERIFY(writeBytes(dir.filePath("series/book (travel)/00.jpg"), "incomplete"));
        QVERIFY(writeBytes(dir.filePath("series/book (travel)/01.jpg"), taggedJpeg(6)));
        // A catalog cover can still be read when its suffix is inaccurate.
        QVERIFY(QFile::copy(page(1), dir.filePath("series/book2 (travel)/02.jpg")));
        const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.7z");
        QVERIFY(QFile::copy(src, dir.filePath("series/nested.7z")));
        CatalogRecord request{};
        request.name = "Hierarchy";
        request.path = dir.path();
        auto *job = indexCatalog(manager, request);
        QVERIFY(job);
        const auto record = job->result();
        QVERIFY(record.created);
        const auto cleanup = qScopeGuard([&] { manager->deleteCatalog(record.id); });

        const auto remove = qScopeGuard([] { QSqlDatabase::removeDatabase("catalog-check"); });
        auto db = QSqlDatabase::addDatabase("QSQLITE", "catalog-check");
        db.setDatabaseName(qApp->catalogDatabasePath());
        QVERIFY(db.open());
        QSqlQuery check(db);
        QVERIFY(check.exec(QString("SELECT count(*) FROM t_volumes v "
            "JOIN t_volumes p ON v.parent_id=p.id AND p.realname='series' "
            "JOIN t_files f ON f.id=v.frontpage_id AND f.volume_id=v.id AND f.created_at IS NOT NULL "
            "JOIN t_fileorders o ON o.id=f.id AND o.volume_id=v.id "
            "JOIN t_thumbnails t ON t.id=f.thumb_id AND t.id=v.thumb_id "
            "WHERE v.catalog_id=%1").arg(record.id)));
        QVERIFY(check.next());
        QCOMPARE(check.value(0).toInt(), 3);
        check.finish();
        QCOMPARE(manager->volumes().size(), initial + 5);
        const auto base = manager->catalogs().value(record.id).baseVolumeId;
        QVERIFY(base > 0);
        QCOMPARE(record.baseVolumeId, base);
        int oriented = 0;
        for (const auto &volume : manager->volumes()) {
            if (volume.fileName == "series")
                QCOMPARE(volume.parentId, base);
            if (volume.fileName == "book (travel)") {
                QCOMPARE(volume.catalogId, record.id);
                QVERIFY(volume.thumbnailId > 0);
                const auto thumb = QImage::fromData(volume.thumbnail);
                QVERIFY(thumb.height() > thumb.width());
                ++oriented;
            }
        }
        QCOMPARE(oriented, 1);
        const auto tags = manager->tagsByCount();
        QVERIFY(!tags.isEmpty());
        QCOMPARE(tags.first().name, QString("travel"));
        QCOMPARE(tags.first().count, 2);
    }

    void missingCatalogRoot()
    {
        auto *manager = window->findChild<ThumbnailManager *>();
        QVERIFY(manager);
        const auto initial = manager->catalogs().size();
        CatalogRecord missing{};
        missing.name = "Unavailable";
        missing.path = liveFolders.filePath("absent");
        QSignalSpy created(manager, &ThumbnailManager::catalogCreated);
        auto *job = indexCatalog(manager, missing);
        QVERIFY(job);
        const auto records = job->future().results();
        QCOMPARE(records.size(), 1);
        QVERIFY(!records.first().created);
        QCOMPARE(created.size(), 0);
        QCOMPARE(manager->catalogs().size(), initial);
    }

    void catalogSerialRollback()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QDir root(directory.path());
        QVERIFY(root.mkpath("first (Blue)/stop"));
        QVERIFY(root.mkpath("second (Blue)/child"));
        QVERIFY(QFile::copy(page(1), root.filePath("second (Blue)/child/cover.png")));
        const auto path = root.filePath("books.db");
        ThumbnailManager manager(nullptr, path);
        const auto remove = qScopeGuard([] { QSqlDatabase::removeDatabase("catalog-batch"); });
        auto db = QSqlDatabase::addDatabase("QSQLITE", "catalog-batch");
        db.setDatabaseName(path);
        QVERIFY(db.open());
        QSqlQuery query(db);
        // Roll back after the first tag ID has been allocated. The second
        // transaction must resolve that same tag against committed data.
        QVERIFY(query.exec("CREATE TRIGGER stop_child BEFORE INSERT ON t_volumes WHEN NEW.realname='stop' "
                           "BEGIN SELECT RAISE(ABORT, 'child interrupted'); END"));

        auto *pool = QThreadPool::globalInstance();
        const int threads = pool->maxThreadCount();
        const auto restore = qScopeGuard([&] { pool->setMaxThreadCount(threads); });
        pool->setMaxThreadCount(1);
        const CatalogRecord first{.name = "first", .path = root.filePath("first (Blue)")};
        const CatalogRecord second{.name = "second", .path = root.filePath("second (Blue)")};
        QSignalSpy created(&manager, &ThumbnailManager::catalogCreated);
        auto *job = manager.idleCatalogWatcher();
        QVERIFY(job);
        QSignalSpy finished(job, &QFutureWatcherBase::finished);
        QCOMPARE(manager.createCatalogAsync({first, second}, volumeOptions()), job);
        QVERIFY(!finished.isEmpty() || finished.wait(15000));
        const auto batch = job->future().results();
        QCOMPARE(batch.size(), 2);
        QVERIFY(!batch.first().created && batch.last().created);
        QCOMPARE(created.size(), 1);
        QCOMPARE(manager.catalogs().size(), 1);
        QCOMPARE(manager.volumes().size(), 2);
        const auto tags = manager.tagsForVolume(batch.last().baseVolumeId);
        QCOMPARE(tags.size(), 1);
        QCOMPARE(tags.first().name, QString("Blue"));
        QCOMPARE(job->progressValue(), job->progressMaximum());
    }

    void catalogOrderFailure()
    {
        auto *manager = window->findChild<ThumbnailManager *>();
        QVERIFY(manager);
        const auto initial = manager->catalogs().size();
        const auto remove = qScopeGuard([] { QSqlDatabase::removeDatabase("order-check"); });
        auto db = QSqlDatabase::addDatabase("QSQLITE", "order-check");
        db.setDatabaseName(qApp->catalogDatabasePath());
        QVERIFY(db.open());
        QSqlQuery query(db);
        // Interrupt the final step of an otherwise valid catalog in the disposable profile.
        QVERIFY(query.exec("CREATE TRIGGER stop_order BEFORE INSERT ON t_volumeorders "
                           "BEGIN SELECT RAISE(ABORT, 'ordering interrupted'); END"));
        const auto undo = qScopeGuard([&] { query.exec("DROP TRIGGER stop_order"); });
        CatalogRecord request{};
        request.name = "Interrupted";
        request.path = root() + "/fixtures/books";
        auto *job = indexCatalog(manager, request);
        QVERIFY(job);
        const auto records = job->future().results();
        QCOMPARE(records.size(), 1);
        QVERIFY(!records.first().created);
        QCOMPARE(manager->catalogs().size(), initial);
        QVERIFY(query.exec("SELECT (SELECT COUNT(*) FROM t_volumes) - COUNT(*) FROM t_volumeorders"));
        QVERIFY(query.next());
        QCOMPARE(query.value(0).toInt(), 0);
    }

    void catalogShutdown()
    {
        const auto path = liveFolders.filePath("local-catalog.db");
        QVERIFY(!QFileInfo::exists(path));
        const auto remove = qScopeGuard([] { QSqlDatabase::removeDatabase("catalog-lock"); });
        auto db = QSqlDatabase::addDatabase("QSQLITE", "catalog-lock");
        db.setDatabaseName(path);
        QVERIFY(db.open());
        const auto connections = QSqlDatabase::connectionNames().size();
        QSqlQuery lock(db);
        CatalogRecord request{};
        request.name = "Books";
        request.path = root() + "/fixtures/books";
        {
            ThumbnailManager manager(nullptr, path);
            auto *empty = manager.createCatalogAsync({}, volumeOptions());
            QVERIFY(empty);
            QTRY_VERIFY(empty->isFinished());
            QVERIFY(empty->future().results().isEmpty());
            QVERIFY(manager.volumes().isEmpty());
            QVERIFY(lock.exec("BEGIN EXCLUSIVE"));
            auto *job = manager.createCatalogAsync({request}, volumeOptions());
            QVERIFY(job);
            QVERIFY(!manager.idleCatalogWatcher());
            QVERIFY(!manager.createCatalogAsync({request}, volumeOptions()));
            bool released = false;
            QTimer::singleShot(150, &manager, [&] { released = lock.exec("COMMIT"); });
            QTRY_VERIFY_WITH_TIMEOUT(job->isFinished(), 10000);
            QVERIFY(released);
            QVERIFY(job->result().created);
            QCOMPARE(manager.volumes().size(), 13);
            QVERIFY(lock.exec("CREATE TRIGGER stop_delete BEFORE DELETE ON t_volumes "
                              "BEGIN SELECT RAISE(ABORT, 'delete interrupted'); END"));
            QVERIFY(!manager.deleteCatalog(job->result().id));
            QVERIFY(lock.exec("DROP TRIGGER stop_delete"));
            QVERIFY(lock.exec("SELECT COUNT(*) FROM t_thumbnails"));
            QVERIFY(lock.next());
            QCOMPARE(lock.value(0).toInt(), 12);
            lock.finish();
            QVERIFY(manager.deleteAllCatalogs());
            QVERIFY(manager.volumes().isEmpty());
        }
        QCOMPARE(QSqlDatabase::connectionNames().size(), connections);

        QFuture<CatalogRecord> active;
        {
            ThumbnailManager manager(nullptr, path);
            QList<CatalogRecord> batch;
            for (int i = 0; i < 10; ++i)
                batch.append(request);
            auto *job = manager.idleCatalogWatcher();
            QVERIFY(job);
            QSignalSpy started(job, &QFutureWatcherBase::progressRangeChanged);
            QCOMPARE(manager.createCatalogAsync(batch, volumeOptions()), job);
            active = job->future();
            QVERIFY(started.wait(15000));
            QVERIFY(job->isRunning());
            manager.volumes();
        }
        QVERIFY(active.isFinished());
        QVERIFY(active.isCanceled());
        QCOMPARE(QSqlDatabase::connectionNames().size(), connections);
        QVERIFY(lock.exec("SELECT (SELECT COUNT(*) FROM t_volumes) - COUNT(*) FROM t_volumeorders"));
        QVERIFY(lock.next());
        QCOMPARE(lock.value(0).toInt(), 0);
    }

    void catalogDrop()
    {
        DatabaseSettingDialog settings;
        settings.setForEditing(false);
        QMimeData data;
        const QString path = root() + "/fixtures/books";
        data.setUrls({QUrl::fromLocalFile(path)});
        QDropEvent event(QPoint(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        settings.dropEvent(&event);
        QCOMPARE(QDir::fromNativeSeparators(settings.path()), path);
        QCOMPARE(settings.name(), QString("books"));
    }

    void pendingCatalogEdit()
    {
        auto *manager = window->findChild<ThumbnailManager *>();
        QVERIFY(manager);
        const auto saved = manager->catalogs();
        QVERIFY(saved.contains(1));
        ManageDatabaseDialog dialog;
        dialog.setThumbnailManager(manager);
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(root() + "/fixtures"),
                      QUrl::fromLocalFile(root() + "/fixtures/books")});
        QDropEvent event(QPoint(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        dialog.dropEvent(&event);
        auto *tree = dialog.findChild<QTreeWidget *>("treeWidget");
        QVERIFY(tree);
        auto pending = tree->findItems("* books", Qt::MatchExactly);
        QCOMPARE(pending.size(), 1);
        tree->setCurrentItem(pending.first());
        QTimer::singleShot(0, &dialog, [&] {
            auto *editor = dialog.findChild<DatabaseSettingDialog *>();
            if (editor) {
                editor->findChild<QLineEdit *>("nameEdit")->setText("New queue entry");
                editor->accept();
            }
        });
        dialog.onEditButton_clicked();
        QCOMPARE(manager->catalogs().value(1).name, saved.value(1).name);
        QCOMPARE(tree->findItems("* New queue entry", Qt::MatchExactly).size(), 1);
    }

    void catalogRetry()
    {
        auto *manager = window->findChild<ThumbnailManager *>();
        QVERIFY(manager);
        const auto saved = manager->catalogs().size();
        ManageDatabaseDialog dialog;
        dialog.setThumbnailManager(manager);
        QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(folder.mkpath("."));
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(folder.path())});
        QDropEvent event(QPoint(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
        dialog.dropEvent(&event);
        dialog.show();
        auto *button = dialog.findChild<QPushButton *>("cancelButton");
        QVERIFY(button && button->isVisible());
        QList<QMessageBox::Icon> messages;
        QTimer answer;
        connect(&answer, &QTimer::timeout, &dialog, [&] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                messages.append(box->icon());
                box->accept();
            }
        });
        answer.start(5);
        QVERIFY(QDir().rmdir(folder.path()));
        button->click();
        QTRY_COMPARE(messages.size(), 1);
        QCOMPARE(messages.first(), QMessageBox::Warning);
        QVERIFY(button->isEnabled() && button->isVisible());
        QCOMPARE(manager->catalogs().size(), saved);
        QVERIFY(folder.mkpath("."));
        QVERIFY(QFile::copy(page(0), folder.filePath("cover.png")));
        button->click();
        dialog.reject();
        QVERIFY(!button->isEnabled());
        QTRY_COMPARE(messages.size(), 2);
        QCOMPARE(manager->catalogs().size(), saved);
        QVERIFY(button->isEnabled() && button->isVisible());
        button->click();
        QTRY_COMPARE(messages.size(), 3);
        QCOMPARE(messages.last(), QMessageBox::Information);
        QCOMPARE(manager->catalogs().size(), saved + 1);
        QVERIFY(!button->isVisible());
        dialog.reject();
    }


    void catalogControls_data()
    {
        QTest::addColumn<QString>("control");
        for (const auto *name : {"management", "main-mode", "panel-mode", "search"})
            QTest::newRow(name) << QString(name);
    }

    void catalogControls()
    {
        QFETCH(QString, control);
        auto &settings = qApp->profile().catalog;
        const auto saved = settings;
        const auto startup = qApp->profile().window.startupPanel;
        auto *manager = window->findChild<ThumbnailManager *>();
        QVERIFY(manager);
        auto *searchOption = action("actionSearchTitleWithOptions");
        auto *listAction = action("actionCatalogViewList");
        auto *iconAction = action("actionCatalogViewIcon");
        auto *plainAction = action("actionCatalogViewIconNoText");
        QVERIFY(searchOption && listAction && iconAction && plainAction);
        QTemporaryDir directory;
        int temporaryId = 0;
        const auto restore = qScopeGuard([&] {
            window->closeAllDockedWindow();
            if (temporaryId)
                manager->deleteCatalog(temporaryId);
            settings = saved;
            searchOption->setChecked(saved.searchTitleWithOptions);
            listAction->setChecked(saved.viewMode == qvEnums::List);
            iconAction->setChecked(saved.viewMode == qvEnums::Icon);
            plainAction->setChecked(saved.viewMode == qvEnums::IconNoText);
            qApp->profile().window.startupPanel = startup;
        });
        if (control == "search") {
            const auto path = directory.filePath("Book (filterpin)");
            QVERIFY(directory.isValid() && QDir().mkpath(path));
            QVERIFY(QFile::copy(page(1), QDir(path).filePath("cover.png")));
            auto *job = indexCatalog(manager, {.name = "Search", .path = path});
            QVERIFY(job && job->result().created);
            temporaryId = job->result().id;
            if (searchOption->isChecked())
                searchOption->trigger();
        }
        iconAction->trigger();
        window->createCatalogWindow(true);
        auto *catalog = window->findChild<CatalogWindow *>();
        QVERIFY(catalog);
        auto *list = catalog->findChild<QListView *>("volumeList");
        QVERIFY(list);
        if (control == "management") {
            auto *manage = catalog->findChild<QAction *>("actionManageCatalogs");
            QVERIFY(manage);
            bool opened = false;
            QObject context;
            QTimer::singleShot(0, &context, [&] {
                if (auto *dialog = qobject_cast<ManageDatabaseDialog *>(QApplication::activeModalWidget())) {
                    opened = true;
                    dialog->reject();
                }
            });
            manage->trigger();
            QVERIFY(opened);
            QCOMPARE(settings.viewMode, qvEnums::Icon);
        } else if (control == "main-mode") {
            listAction->trigger();
            QCOMPARE(list->viewMode(), QListView::ListMode);
            QCOMPARE(list->gridSize(), list->model()->index(0, 0).data(Qt::SizeHintRole).toSize());
            auto *local = catalog->findChild<QAction *>("actionFolderViewList");
            QVERIFY(local && local->isChecked());
        } else if (control == "panel-mode") {
            auto *local = catalog->findChild<QAction *>("actionFolderViewIconNoText");
            QVERIFY(local);
            local->trigger();
            QCOMPARE(settings.viewMode, qvEnums::IconNoText);
            QVERIFY(plainAction->isChecked());
        } else {
            auto *search = catalog->findChild<QComboBox *>("searchCombo");
            QVERIFY(search);
            search->setEditText("FILTERPIN -missing");
            QCOMPARE(list->model()->rowCount(), 1);
            searchOption->trigger();
            QCOMPARE(list->model()->rowCount(), 0);
            searchOption->trigger();
            QCOMPARE(list->model()->rowCount(), 1);
        }
    }

    void catalogNavigation()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        const auto mode = qApp->profile().catalog.viewMode;
        const auto restore = qScopeGuard([&] {
            window->closeAllDockedWindow();
            action("actionSortByFileName")->trigger();
            qApp->profile().catalog.viewMode = mode;
        });
        action("actionSortByFileNameDescending")->trigger();
        window->createCatalogWindow(true);
        auto *catalog = window->findChild<CatalogWindow *>();
        QVERIFY(catalog);
        auto *listAction = catalog->findChild<QAction *>("actionFolderViewList");
        QVERIFY(listAction);
        listAction->trigger();
        auto *search = catalog->findChild<QComboBox *>("searchCombo");
        auto *list = catalog->findChild<QListView *>("volumeList");
        QVERIFY(search && list);
        auto *model = list->model();
        QVERIFY(model->rowCount() >= 13);
        search->setEditText("book.7z");
        catalog->onLineEdit_editingFinished();
        QCOMPARE(model->rowCount(), 1);
        QPersistentModelIndex book(model->index(0, 0));
        QVERIFY(book.isValid());
        catalog->on_itemDoubleClicked(book);
        QTRY_COMPARE(center(), pageColor(12));
        action("actionNextPage")->trigger();
        QTRY_COMPARE(center(), pageColor(11));
        QCOMPARE(model->rowCount(book), 0);
        QVERIFY(!model->index(0, 1).isValid());
        QVERIFY(!model->index(-1, 0).isValid());
        search->setEditText("no such title");
        catalog->onLineEdit_editingFinished();
        QVERIFY(!book.isValid());
        QCOMPARE(model->rowCount(), 0);
        catalog->on_itemDoubleClicked({});
        search->clearEditText();
        catalog->onLineEdit_editingFinished();
        QVERIFY(model->rowCount() >= 13);
    }

    void readerLifetime()
    {
        const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.7z");
        QPointer<IFileLoader> owned;
        {
            VolumeManagerBuilder builder(src, volumeOptions());
            auto volume = builder.build(true);
            QVERIFY(volume);
            owned = volume->FileLoader();
            QVERIFY(owned);
            QCOMPARE(volume->size(), 12);
        }
        QVERIFY(!owned);
    }

    void prefetchedBookOwnership()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        const auto src = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir().filePath("pages.cbz");
        QThreadPool pool;
        auto future = QtConcurrent::run(&pool, [builder = VolumeManagerBuilder(src, volumeOptions())] {
            return builder.buildAsync(true);
        });
        QTRY_VERIFY(future.isFinished());
        std::unique_ptr<VolumeManager> volume(future.result());
        QVERIFY(volume);
        QCOMPARE(volume->thread(), pages->thread());
        QCOMPARE(volume->FileLoader()->thread(), pages->thread());
        QCOMPARE(volume->getIndexedImageContent(0).pixels.pixelColor(0, 0), pageColor(1));
    }

    void prefetchOrder()
    {
        const auto check = [](Prefetch mode, int capacity, std::initializer_list<int> order) {
            return std::ranges::equal(prefetchOffsets(mode, capacity), order);
        };
        QVERIFY(check(Prefetch::Normal, 6, {0, 1, 2, 3, -1, -2}));
        QVERIFY(check(Prefetch::Forward, 10, {8, 9, 0, 1, 2, 3, 4, 5, 6, 7}));
        QVERIFY(check(Prefetch::Backward, 10, {-7, -8, 0, 1, -1, -2, -3, -4, -5, -6}));
        QVERIFY(check(Prefetch::Backward, 1, {0}));
        QVERIFY(check(Prefetch::Jump, 4, {0, 1, 10, 11}));
        QVERIFY(check(Prefetch::Cover, 12, {0, 1}));
    }

    void imageCacheOrder()
    {
        FutureCache<int> cache(2, false);
        cache.insert("A", QtFuture::makeReadyValueFuture(1));
        cache.insert("B", QtFuture::makeReadyValueFuture(2));
        QVERIFY(!cache.retain("absent"));
        QVERIFY(!cache.value("absent").isValid());
        QVERIFY(!cache.contains("absent"));
        QCOMPARE(cache.keys(), QStringList({"B", "A"}));
        cache.retain("A");
        cache.insert("C", QtFuture::makeReadyValueFuture(3));
        QCOMPARE(cache.keys(), QStringList({"C", "A"}));
        QCOMPARE(cache.value("A").result(), 1);
        QCOMPARE(cache.keys(), QStringList({"C", "A"}));
        cache.remove("C");
        cache.insert("A", QtFuture::makeReadyValueFuture(4));
        QCOMPARE(cache.keys(), QStringList({"A"}));
        QCOMPARE(cache.value("A").result(), 4);
    }

    void cacheReplacement()
    {
        OwnedFutureCache<QObject> cache(1);
        QPointer<QObject> old = new QObject(this);
        QPointer<QObject> current = new QObject(this);
        cache.insert("book", QtFuture::makeReadyValueFuture(old.data()));
        cache.insert("book", QtFuture::makeReadyValueFuture(current.data()));
        QVERIFY(!old);
        QVERIFY(current);
        cache.clear();
        QVERIFY(!current);
    }

    void cacheEviction()
    {
        OwnedFutureCache<QObject> cache(1);
        QPromise<QObject *> pending;
        pending.start();
        QPointer<QObject> first = new QObject;
        QPointer<QObject> second = new QObject;
        std::atomic_bool onOwner{false};
        connect(first, &QObject::destroyed, this, [&] {
            onOwner = QThread::currentThread() == thread();
        }, Qt::DirectConnection);
        cache.insert("A", pending.future());
        cache.insert("B", QtFuture::makeReadyValueFuture(second.data()));
        pending.addResult(first.data());
        pending.finish();
        cache.clear();
        QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
        QVERIFY(onOwner);
        QVERIFY(!first);
        QVERIFY(!second);
    }

    void recursiveSwitch()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        const auto recursive = qApp->profile().files.recursive;
        const auto restore = qScopeGuard([&] { qApp->profile().files.recursive = recursive; });
        qApp->profile().files.recursive = true;
        QDir dir(liveFolders.filePath(QTest::currentTestFunction()));
        QString nested;
        for (int i = 0; i < 32; ++i) {
            nested += "x/";
            QVERIFY(dir.mkpath(nested));
            QVERIFY(QFile::copy(page(i % 20), dir.filePath(nested + "cover.png")));
        }
        const auto other = liveFolders.filePath("other-root");
        QVERIFY(QDir().mkpath(other));
        QVERIFY(QFile::copy(page(18), other + "/end.png"));
        QVERIFY(pages->loadVolume(dir.path()));
        QCOMPARE(pages->size(), 32);
        for (int i = 0; i < 31; ++i)
            QVERIFY(pages->nextPage());
        QTRY_COMPARE(center(), pageColor(11));
        for (int i = 0; i < 6; ++i) {
            QVERIFY(pages->loadVolume(dir.filePath(nested + "cover.png"), false));
            QVERIFY(pages->loadVolume(other));
        }
        QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
        QCoreApplication::processEvents();
        QCOMPARE(pages->size(), 1);
        QCOMPARE(pages->currentPageName(), QString("end.png"));
        QTRY_COMPARE(center(), pageColor(18));
    }

    void linkedFolders()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        const auto effect = qApp->profile().shader.effect;
        const auto restore = qScopeGuard([&] { qApp->profile().shader.effect = effect; });
        const QDir source(root() + "/links/source-pages");
        const QDir linked(root() + "/links/linked-pages");
        const QFileInfo link(linked.path());
        QVERIFY(link.isSymLink() || link.isJunction());
        QCOMPARE(QDir::fromNativeSeparators(link.isJunction() ? link.junctionTarget() : link.symLinkTarget()), source.absolutePath());
        measurements["linkedFolderKind"] = link.isJunction() ? "junction" : "symlink";
        QJsonArray trials;
        int n = 0;
        for (auto filter : {qvEnums::CpuBicubic, qvEnums::CpuLanczos3, qvEnums::CpuLanczos4}) {
            qApp->profile().shader.effect = filter;
            for (const auto &folder : {source, linked}) {
                const auto name = QString::number(++n) + "/photo.png";
                QVERIFY(source.mkpath(QString::number(n)));
                QVERIFY(QFile::copy(page(n), source.filePath(name)));
                const int before = paints;
                QElapsedTimer clock;
                clock.start();
                QVERIFY(pages->loadVolume(folder.filePath(name), false));
                const auto elapsed = waitForPage(n, before, clock);
                QVERIFY(elapsed >= 0);
                trials.append(elapsed);
            }
        }
        measurements["linkedFolderOpenMs"] = trials;

        auto *manager = window->findChild<ThumbnailManager *>();
        QVERIFY(manager);
        const auto initial = manager->volumes().size();
        CatalogRecord request{};
        request.name = "Linked pages";
        request.path = root() + "/links";
        auto *job = indexCatalog(manager, request);
        QVERIFY(job);
        QVERIFY(job->result().created);
        // The root, one copy of the source and six books.
        QCOMPARE(manager->volumes().size(), initial + 8);
    }

    void memoryDiagnostics()
    {
        QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
        const auto dir = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir();
        QJsonArray samples;
        for (int i = 0; i < 32; ++i) {
            {
                const auto path = dir.filePath(i % 2 ? "pages.7z" : "pages.cbz");
                VolumeManagerBuilder builder(path, volumeOptions());
                auto volume = builder.build(true);
                QVERIFY(volume);
                const int index = i % 12;
                QCOMPARE(volume->getIndexedImageContent(index).pixels.pixelColor(0, 0), pageColor(index + 1));
            }
            if (i % 8 == 7) {
                QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
#ifdef _DEBUG
                QVERIFY(_CrtCheckMemory());
#endif
                samples.append(processSample());
            }
        }
        measurements["archiveCycles"] = samples;
        const int before = samples.first().toObject()["handles"].toInt();
        const int after = samples.last().toObject()["handles"].toInt();
        QVERIFY(before > 0 && after <= before + 4);
    }

#ifdef Q_OS_WIN
    void programFilesLocation()
    {
        const auto programFiles = qEnvironmentVariable("ProgramFiles");
        QVERIFY(!programFiles.isEmpty());
        QCOMPARE(QVApplication::settingsDirectory(QDir(programFiles).filePath("QuickViewer")),
                 QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        QCOMPARE(QVApplication::settingsDirectory(root()), root());
        const QString base = "C:\\Program Files";
        QVERIFY(QVApplication::isProgramFilesDirectory("c:/program files/QuickViewer", base));
        QVERIFY(!QVApplication::isProgramFilesDirectory("C:/Program Files Backup/QuickViewer", base));
        QVERIFY(!QVApplication::isProgramFilesDirectory("C:/Portable/QuickViewer", QString()));
        QVERIFY(!QVApplication::isProgramFilesDirectory("C:/Users/Test/AppData/Local/Programs/QuickViewer", base));
    }
#endif

    void restartSession()
    {
        const auto mode = qEnvironmentVariable("QV_TEST_RESTART");
        if (mode.isEmpty()) {
            QVERIFY(QFileInfo(qApp->catalogDatabasePath()).size() > 0);
            return;
        }
        const auto path = mode == "empty-db" ? root() + "/custom/empty.db" : root() + "/別の場所/books.db";
        if (mode == "select-text" || mode == "reload-text") {
            auto *languages = window->findChild<QMenu *>("menuChange_Language");
            auto *files = window->findChild<QMenu *>("menuFile");
            QVERIFY(languages && files && !languages->actions().isEmpty());
            auto *useText = languages->actions().last();
            if (mode == "select-text") {
                QVERIFY(!useText->isChecked());
                useText->trigger();
            }
            QVERIFY(useText->isChecked());
            QVERIFY(qApp->languageSelector()->ForceUseText());
            QCOMPARE(files->title(), QString("Local text"));
            return;
        }
        if (mode == "renderer-auto" || mode == "renderer-explicit") {
            QVERIFY(qApp->profile().ui.direct2D);
            // The test forces the offscreen integration on the command line.
            // Check the selection made before Qt parsed that argument.
            QCOMPARE(QGuiApplication::platformName(), QString("offscreen"));
            QCOMPARE(qEnvironmentVariable("QT_QPA_PLATFORM"),
                     mode == "renderer-explicit" ? QString("offscreen") : QString("direct2d"));
            return;
        }
        if (mode.startsWith("custom-profile")) {
            QCOMPARE(qApp->profile().view.fitMode, qvEnums::FitToWidth);
            QCOMPARE(qApp->profile().view.background, QColor(0x33, 0x66, 0x99));
            QCOMPARE(qApp->profile().decode.svg, QString("qtsvg"));
            QVERIFY(qApp->profile().window.hideMenuBarPermanently);
            QVERIFY(qApp->profile().slideshow.random);
            QCOMPARE(qApp->profile().window.titleFormat, QString("Album %f"));
            QCOMPARE(qApp->profile().history.limit, 17);
            QCOMPARE(qApp->profile().bookmarks.items, QStringList({"one.cbz", "two.7z"}));
            QCOMPARE(window->shortcuts().keys.keyMaps().value("actionRotate"), QKeySequence("Ctrl+Shift+R"));
            QCOMPARE(window->shortcuts().mouse.keyMaps().value("actionNextPage").toString(),
                     QString("Alt+::WheelDown"));
            return;
        }
        if (mode == "limits") {
            QVERIFY(qApp->profile().cache.volumes >= 1);
            QVERIFY(qApp->profile().cache.images >= 4);
            QVERIFY(qApp->profile().decode.textureLimit >= 1024);
            return;
        }
        if (mode == "write-path") {
            qApp->profile().catalog.databasePath = path;
            QCOMPARE(QDir::fromNativeSeparators(qApp->catalogDatabasePath()), path);
            return;
        }
        if (mode == "read-path" || mode == "check-path" || mode == "empty-db") {
            QCOMPARE(QDir::fromNativeSeparators(qApp->catalogDatabasePath()), path);
            QVERIFY(QFileInfo(path).size() > 0);
            auto *catalogs = window->findChild<ThumbnailManager *>();
            QVERIFY(catalogs);
            CatalogRecord request{};
            if (mode == "check-path") {
                QCOMPARE(catalogs->catalogs().size(), 1);
                return;
            }
            request.name = "Restart";
            request.path = root() + "/pages";
            auto *job = indexCatalog(catalogs, request);
            QVERIFY(job);
            QVERIFY(job->future().resultCount() == 1 && job->result().created);
            return;
        }

        auto *folder = window->findChild<FolderWindow *>();
        auto *splitter = window->findChild<QSplitter *>("catalogSplitter");
        QVERIFY(folder && splitter && folder->isVisible());
        QVERIFY(qApp->profile().window.restore);
        const QSize normal(680, 530);
        if (mode == "set-window") {
            window->resize(normal);
            QTRY_COMPARE(window->size(), normal);
            splitter->setSizes({235, splitter->width() - 235 - splitter->handleWidth()});
            QTRY_COMPARE(folder->width(), 235);
            action("actionSortByModifiedTimeDescending")->trigger();
            return;
        }

        if (mode == "by-time") {
            QCOMPARE(window->property("firstSize").toSize(), normal);
            QVERIFY(action("actionSortByModifiedTimeDescending")->isChecked());
        } else {
            QVERIFY(window->property("firstMaximized").toBool());
            QVERIFY(window->isMaximized());
            QVERIFY(action("actionSortByFileSize")->isChecked());
        }
        QTRY_COMPARE(folder->width(), 235);
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        QTRY_COMPARE(manager->currentPageName(), QString("a.bmp"));
        const auto p = view->viewport()->rect().center();
        QWheelEvent wheel(p, view->viewport()->mapToGlobal(p), {}, QPoint(0, -120),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(view->viewport(), &wheel);
        // Both sorts put c.bmp next. Name order would choose b.bmp.
        QTRY_COMPARE(manager->currentPageName(), QString("c.bmp"));
        QTRY_COMPARE(center(), pageColor(3));
        if (mode == "by-time") {
            action("actionSortByFileSize")->trigger();
            window->showMaximized();
            QTRY_VERIFY(window->isMaximized());
            QTRY_COMPARE(folder->width(), 235);
        }
    }

    void relaunch_data()
    {
        QTest::addColumn<QStringList>("steps");
        QTest::newRow("window-and-sort") << QStringList{"set-window", "by-time", "by-size", "by-size-again"};
        QTest::newRow("catalog") << QStringList{"write-path", "read-path", "check-path"};
        QTest::newRow("invalid-settings") << QStringList{"limits"};
        QTest::newRow("custom-profile") << QStringList{"custom-profile", "custom-profile-again"};
        QTest::newRow("renderer") << QStringList{"renderer-explicit", "renderer-auto"};
        QTest::newRow("text-translation") << QStringList{"select-text", "reload-text"};
        QTest::newRow("empty-catalog") << QStringList{"empty-db"};
    }

    void relaunch()
    {
        QFETCH(QStringList, steps);
        const bool renderer = steps.first() == "renderer-explicit";
        const QDir profile(root() + "/restart-" + QTest::currentDataTag() + (renderer ? QStringLiteral("-描画") : QString()));
        QVERIFY(profile.mkpath("pages"));
        const auto program = profile.filePath("tst_viewer.exe");
        QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), program));
        // Invoke-QtTest places the selected MSVC runtime beside the driver.
        // Keep the same runtime for each isolated copy, including Debug.
        const QDir driver(root());
        for (const auto &dll : driver.entryList({"*.dll"}, QDir::Files))
            QVERIFY(QFile::copy(driver.filePath(dll), profile.filePath(dll)));
        auto image = [&](const QString &file, int index, int rank) {
            QImage page(64 + rank * 16, 64, QImage::Format_RGB32);
            page.fill(pageColor(index));
            QFile out(profile.filePath("pages/" + file));
            return out.open(QIODevice::WriteOnly) && page.save(&out, "BMP") && out.flush()
                && out.setFileTime(QDateTime::currentDateTimeUtc().addDays(-rank), QFile::FileModificationTime);
        };
        QVERIFY(image("a.bmp", 1, 1));
        QVERIFY(image("b.bmp", 2, 3));
        QVERIFY(image("c.bmp", 3, 2));
        const auto ini = profile.filePath("quickviewer.ini");
        const auto limits = steps.first() == "limits";
        QByteArray settings = "[File]\nProhibitMultipleRunning=false\n"
                              "[Folder]\nSaveFolderViewWidth=true\nOpenVolumeWithProgress=false\n"
                              "[WindowState]\nRestoreWindowState=true\n[View]\n";
        if (limits)
            settings += "ShowOptionViewOnStartup=NoViewStartup\nMaxTextureSize=0\nMaxVolumesCache=0\nMaxImagesCache=0\n";
        else
            settings += "ShowOptionViewOnStartup=FolderStartup\n";
        if (renderer)
            settings += "UseDirect2D=true\n";
        if (steps.first() == "select-text") {
            settings += "[Others]\nUiLanguage=English\n";
            QVERIFY(profile.mkpath("translations"));
            QVERIFY(writeBytes(profile.filePath("translations/languages.ini"),
                               "[QLanguageSelector]\nReverseFile=Reverse.txt\n[English]\n"
                               "Code=en\nCaption=English\nTextFile=English.txt\n"));
            QVERIFY(writeBytes(profile.filePath("translations/Reverse.txt"), "[MainWindow]\nmenu=&File\n"));
            QVERIFY(writeBytes(profile.filePath("translations/English.txt"), "[MainWindow]\nmenu=Local text\n"));
        }
        if (steps.first() == "empty-db") {
            QVERIFY(profile.mkpath("custom"));
            QVERIFY(writeBytes(profile.filePath("custom/empty.db"), {}));
            settings += "[Catalog]\nCatalogDatabasePath=custom/empty.db\n";
        }
        const bool custom = steps.first() == "custom-profile";
        if (custom) {
            settings += "ImageFitMode=FitToWidth\nBackgroundColor=ff336699\nHowToLoadSVG=qsvg\n"
                        "HideMenuBarParmanently=true\nSlideshowRandomly=true\nTitleTextFormat=Album %f\n"
                        "[KeyConfig]\nactionRotate=Ctrl+Shift+R\n[MouseConfig]\nactionNextPage=Alt+::WheelDown\n"
                        "[Extra]\nKeepMe=custom\n";
            settings.replace("[File]\n", "[File]\nMaxHistoryCount=17\nBookmarks=one.cbz, two.7z\n");
        }
        QVERIFY(writeBytes(ini, settings));
        for (const auto &step : steps) {
            QProcess child;
            child.setProgram(program);
            child.setWorkingDirectory(profile.path());
            child.setProcessChannelMode(QProcess::MergedChannels);
            child.setStandardOutputFile(profile.filePath(step + ".log"));
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("QV_TEST_VIEWER", profile.path());
            env.insert("QV_TEST_RESTART", step);
            if (step == "renderer-auto")
                env.remove("QT_QPA_PLATFORM");
            child.setProcessEnvironment(env);
            if (renderer)
                child.setArguments({"-platform", "offscreen"});
            else if (!limits)
                child.setArguments({profile.filePath("pages/a.bmp")});
            child.start();
            QVERIFY2(child.waitForStarted(5000), qPrintable(child.errorString()));
            if (!child.waitForFinished(35000)) {
                child.kill();
                child.waitForFinished(5000);
                QFAIL(qPrintable("Restart stalled in " + step));
            }
            for (const auto &name : {"viewer.xml", "viewer.json", "closed.json", "quickviewer.ini"}) {
                const auto source = profile.filePath(name);
                if (QFileInfo::exists(source))
                    QVERIFY(QFile::copy(source, profile.filePath(step + "-" + name)));
            }
            QVERIFY2(child.exitStatus() == QProcess::NormalExit && !child.exitCode(),
                     qPrintable("Check " + profile.filePath(step + ".log")));
            if (custom) {
                QSettings saved(ini, QSettings::IniFormat);
                QCOMPARE(saved.value("View/HowToLoadSVG").toString(), QString("qtsvg"));
                QCOMPARE(saved.value("Extra/KeepMe").toString(), QString("custom"));
                QVERIFY(!saved.contains("Catalog/CatalogDatabasePath"));
            }
        }
    }

    void largePage_data()
    {
        QTest::addColumn<QSize>("original");
        QTest::addColumn<QString>("format");
        QTest::addColumn<bool>("keep");
        QTest::newRow("portrait") << QSize(3000, 4484) << QString("jpg") << false;
        QTest::newRow("landscape") << QSize(7360, 4700) << QString("jpg") << false;
        QTest::newRow("odd-edges") << QSize(1031, 2075) << QString("png") << false;
        QTest::newRow("full") << QSize(2049, 1025) << QString("jpg") << true;
    }

    void largePage()
    {
        QFETCH(QSize, original);
        QFETCH(QString, format);
        QFETCH(bool, keep);
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager);
        const QDir folder(liveFolders.filePath(QString("large-") + QTest::currentDataTag()));
        QVERIFY(folder.mkpath("."));
        const auto file = folder.filePath("first." + format);
        {
            QImage source(original, QImage::Format_RGB32);
            QVERIFY(!source.isNull());
            source.fill(Qt::green);
            QPainter painter(&source);
            painter.fillRect(source.width() - 3, 0, 3, source.height(), Qt::red);
            painter.fillRect(0, source.height() - 1, source.width(), 1, Qt::blue);
            painter.end();
            QVERIFY(source.save(file));
        }
        const auto initialSize = window->size();
        const int limit = qApp->profile().decode.textureLimit;
        const auto shrink = qApp->profile().decode.dontShrink;
        const auto effect = qApp->profile().shader.effect;
        const bool follow = qApp->profile().view.scrollWithCursor;
        const auto restore = qScopeGuard([&] {
            qApp->profile().decode.textureLimit = limit;
            window->resize(initialSize);
            qApp->profile().decode.dontShrink = shrink;
            qApp->profile().view.scrollWithCursor = follow;
            if (!qApp->profile().view.fitting)
                action("actionFitting")->trigger();
            qApp->profile().shader.effect = effect;
        });
        window->resize(original.width() == 7360 ? QSize(1600, 900) : QSize(800, 620));
        qApp->profile().decode.textureLimit = 1024;
        qApp->profile().decode.dontShrink = keep;
        qApp->profile().view.scrollWithCursor = false;
        qApp->profile().shader.effect = qvEnums::Bilinear;
        QVERIFY(manager->loadVolume(file, false));
        QTRY_VERIFY(view->pages().size() == 1 && view->pages().front().image().originalSize == original);
        auto &page = view->pages().front();
        const auto &decoded = page.image().pixels;
        QVERIFY(!decoded.isNull());
        if (keep)
            QCOMPARE(decoded.size(), original);
        else
            QVERIFY(decoded.width() <= 1024 && decoded.height() <= 1024);
        if (format == "png") {
            QVERIFY(decoded.pixelColor(decoded.width() - 1, 0).red() > 100);
            QVERIFY(decoded.pixelColor(0, decoded.height() - 1).blue() > 40);
        }
        for (auto filter : {qvEnums::Bilinear, qvEnums::NearestNeighbor, qvEnums::CpuBicubic,
                            qvEnums::CpuLanczos4, qvEnums::BilinearAndCpuBicubic}) {
            qApp->profile().shader.effect = filter;
            view->readyForPaint();
            const auto fit = original.scaled(view->viewport()->size(), Qt::KeepAspectRatio);
            if (filter == qvEnums::BilinearAndCpuBicubic)
                QTRY_COMPARE(page.image().fitted.pixels().size(), fit);
            const auto bounds = page.bounds();
            QCOMPARE(bounds.size().toSize(), fit);
            const auto middle = view->mapToScene(view->viewport()->rect().center());
            QVERIFY(QLineF(middle, bounds.center()).length() <= 2);
            QVERIFY(qAbs(page.scale() - qreal(fit.width()) / original.width()) < 0.001);
            QVERIFY(center().green() > 240);
        }
        qApp->profile().shader.effect = qvEnums::Bilinear;
        for (int i = 0; i < 10 && (qApp->profile().view.fitting || page.scale() < 1); ++i)
            action("actionZoomIn")->trigger();
        QCOMPARE(page.scale(), 1.0);
        QTRY_COMPARE(page.bounds().size().toSize(), original);
        QCOMPARE(view->sceneRect().size().toSize(), original);
        QCOMPARE(view->horizontalScrollBar()->maximum(), original.width() - view->viewport()->width());
        QCOMPARE(view->verticalScrollBar()->maximum(), original.height() - view->viewport()->height());
        action("actionRotate")->trigger();
        QTRY_COMPARE(page.bounds().size().toSize(), original.transposed());
        QCOMPARE(page.bounds().topLeft().toPoint(), QPoint());
    }

    void resizeAspect()
    {
        QImage wide(320, 40, QImage::Format_RGB32);
        wide.fill(Qt::cyan);
        wide.setColorSpace(QColorSpace::SRgb);
        const auto resized = QZimg::scaled(wide, {160, 90}, Qt::KeepAspectRatio, QZimg::ResizeLanczos4);
        QCOMPARE(resized.size(), QSize(160, 20));
        QCOMPARE(resized.colorSpace(), wide.colorSpace());
        for (int y = 0; y < resized.height(); ++y)
            for (int x = 0; x < resized.width(); ++x)
                QCOMPARE(qAlpha(reinterpret_cast<const QRgb *>(resized.constScanLine(y))[x]), 255);
    }


    void viewportDimensions()
    {
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        const auto initial = window->size();
        const auto restore = qScopeGuard([&] { window->resize(initial); });
        const auto before = view->viewport()->size();
        QCOMPARE(pages->viewportSize(), before);
        window->resize(initial + QSize(31, 47));
        QTRY_VERIFY(view->viewport()->size() != before);
        QCOMPARE(pages->viewportSize(), view->viewport()->size());
    }

    void pagePlacement()
    {
        QCOMPARE(PageLayout::zoomStep(1.0, true), 1.5);
        QCOMPARE(PageLayout::zoomStep(1.0, false), 0.75);
        QCOMPARE(PageLayout::zoomStep(0.9, true), 1.0);
        QCOMPARE(PageLayout::zoomStep(8.0, true), 8.0);
        QCOMPARE(PageLayout::zoomStep(0.1, false), 1.0 / 6);

        PageLayout layout{{801, 600}, qvEnums::FitToRect, 1, 1, true, false, false, true};
        const auto first = layout.place({200, 300}, 0, 0, PageLayout::Whole);
        QCOMPARE(first.visible, QRect(200, 150, 200, 300));
        QCOMPARE(first.scale, 1.0);
        layout.rightToLeft = true;
        QCOMPARE(layout.place({200, 300}, 0, 90, PageLayout::Whole).visible, QRect(400, 200, 300, 200));
        layout.dual = false;
        layout.viewport = {400, 800};
        layout.splitWide = true;
        const auto split = layout.place({801, 780}, 0, 0, PageLayout::Whole);
        QCOMPARE(split.part, PageLayout::FirstHalf);
        QCOMPARE(split.visible, QRect(0, 10, 400, 780));
        QCOMPARE(split.full, QRect(-400, 10, 800, 780));
    }

    void splitPagePixels()
    {
        const auto initialSize = window->size();
        const auto effect = qApp->profile().shader.effect;
        const auto split = qApp->profile().view.splitWide;
        const auto rtl = qApp->profile().view.rightToLeft;
        const auto restore = qScopeGuard([&] {
            qApp->profile().shader.effect = effect;
            qApp->profile().view.splitWide = split;
            qApp->profile().view.rightToLeft = rtl;
            window->resize(initialSize);
        });
        qApp->profile().shader.effect = qvEnums::CpuLanczos4;
        qApp->profile().view.splitWide = true;
        qApp->profile().view.rightToLeft = false;
        window->resize(580, 820);
        const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(folder.mkpath("."));
        QImage source(801, 780, QImage::Format_RGB32);
        source.fill(Qt::blue);
        QPainter painter(&source);
        painter.fillRect(0, 0, 400, 780, Qt::red);
        painter.end();
        const auto file = folder.filePath("spread.png");
        QVERIFY(source.save(file));
        window->loadVolume(file);
        QTRY_COMPARE(center(), QColor(Qt::red));
        const auto atEdge = [&](bool right) {
            const auto size = view->viewport()->size();
            return view->viewport()->grab(QRect(right ? size.width() - 3 : 2,
                                                size.height() / 2, 1, 1)).toImage().pixelColor(0, 0);
        };
        QVERIFY(atEdge(true) != QColor(Qt::blue));
        action("actionNextPage")->trigger();
        QTRY_COMPARE(center(), QColor(Qt::blue));
        QVERIFY(atEdge(false) != QColor(Qt::red));

        // Change target and filter before the first background result returns.
        qApp->profile().shader.effect = qvEnums::BilinearAndCpuBicubic;
        view->readyForPaint();
        window->resize(720, 880);
        qApp->profile().shader.effect = qvEnums::BilinearAndCpuSpline36;
        view->readyForPaint();
        auto &page = view->pages().front();
        QTRY_VERIFY(!page.image().fitted.pixels().isNull());
        QCOMPARE(page.image().fitted.key().effect, qvEnums::BilinearAndCpuSpline36);
        const auto expected = QZimg::scaled(source, page.image().fitted.pixels().size(),
                                            Qt::IgnoreAspectRatio, QZimg::ResizeSpline36);
        QCOMPARE(page.image().fitted.pixels(), expected);
        QCOMPARE(center(), QColor(Qt::blue));
        qApp->profile().view.rightToLeft = true;
        view->readyForPaint();
        QTRY_COMPARE(center(), QColor(Qt::red));
        QVERIFY(atEdge(true) != QColor(Qt::blue));
        action("actionPrevPage")->trigger();
        QTRY_COMPARE(center(), QColor(Qt::blue));
        QVERIFY(atEdge(false) != QColor(Qt::red));
    }


    void zoomControls_data()
    {
        QTest::addColumn<QString>("check");
        for (auto mode : {"center", "fit", "wheel", "percent", "elide"})
            QTest::newRow(mode) << QString(mode);
    }

    void zoomControls()
    {
        QFETCH(QString, check);
        const auto initialSize = window->size();
        const auto effect = qApp->profile().shader.effect;
        const bool follow = qApp->profile().view.scrollWithCursor;
        const bool keepSmall = qApp->profile().view.dontEnlargeSmall;
        const auto statusFormat = qApp->profile().window.statusFormat;
        const auto statusOn = qApp->profile().window.showStatusBar;
        const auto restore = qScopeGuard([&] {
            qApp->profile().shader.effect = effect;
            qApp->profile().view.scrollWithCursor = follow;
            qApp->profile().view.dontEnlargeSmall = keepSmall;
            qApp->profile().window.statusFormat = statusFormat;
            if (!statusOn)
                action("actionShowStatusBar")->trigger();
            if (!qApp->profile().view.fitting)
                action("actionFitting")->trigger();
            window->resize(initialSize);
        });
        if (!statusOn)
            action("actionShowStatusBar")->trigger();
        qApp->profile().view.scrollWithCursor = false;
        qApp->profile().view.dontEnlargeSmall = true;
        qApp->profile().shader.effect = qvEnums::Bilinear;
        window->resize(840, 620);
        const QString longText = QString("Long page name ").repeated(80) + " (end)";
        qApp->profile().window.statusFormat = check == "elide" ? longText : "%m";
        const auto folder = QDir(liveFolders.filePath("zoom-" + check));
        QVERIFY(folder.mkpath("."));
        const auto name = folder.filePath(check + ".png");
        const QSize original = check == "percent" ? QSize(60, 45) : QSize(1500, 900);
        QImage source(original, QImage::Format_RGB32);
        source.fill(Qt::cyan);
        QVERIFY(source.save(name));
        auto *manager = window->findChild<PageManager *>();
        QVERIFY(manager && manager->loadVolume(name, false));
        QTRY_VERIFY(view->pages().size() == 1 && view->pages().front().image().path == check + ".png");
        auto &page = view->pages().front();
        auto *status = window->statusBar()->findChild<QLabel *>("statusLabel");
        QVERIFY(status);
        QVERIFY(qApp->profile().view.fitting);

        if (check == "elide") {
            for (int w : {640, 1720, 750}) {
                window->resize(w, 600);
                QTRY_COMPARE(window->width(), w);
                const auto expected = [&] {
                    return status->fontMetrics().elidedText(longText, Qt::ElideMiddle,
                                                           status->contentsRect().width());
                };
                QTRY_COMPARE(status->text(), expected());
            }
            return;
        }

        if (check == "percent") {
            QTRY_COMPARE(status->text(), QString("100%"));
            action("actionZoomIn")->trigger();
            QTRY_COMPARE(status->text(), QString("150%"));
            action("actionZoomIn")->trigger();
            QTRY_COMPARE(status->text(), QString("200%"));
            action("actionFitting")->trigger();
            QTRY_COMPARE(status->text(), QString("100%"));
            return;
        }

        action("actionZoomIn")->trigger();
        QVERIFY(!qApp->profile().view.fitting);
        if (check == "fit") {
            for (auto *id : {"actionFitToWindow", "actionFitToWidth", "actionFitToWindow"}) {
                action(id)->trigger();
                QVERIFY(qApp->profile().view.fitting);
                QVERIFY(action(id)->isChecked());
                QVERIFY(action("actionFitting")->isChecked());
                const auto fit = original.scaled(view->viewport()->size(), Qt::KeepAspectRatio);
                const int width = qApp->profile().view.fitMode == qvEnums::FitToRect ? fit.width() : view->viewport()->width();
                QCOMPARE(qRound(page.bounds().width()), width);
                action("actionZoomIn")->trigger();
            }
            return;
        }

        if (check == "wheel") {
            const auto before = page.scale();
            const auto p = view->viewport()->rect().center();
            const auto global = view->viewport()->mapToGlobal(p);
            auto &mouse = window->shortcuts().mouse;
            auto saved(mouse);
            QAction context;
            QSignalSpy clicked(&context, &QAction::triggered);
            const auto restoreMouse = qScopeGuard([&] { mouse = saved; });
            mouse.actions()["actionContextMenu"] = &context;
            mouse.updateKey("actionContextMenu", QMouseSequence("+::RightButton, Ctrl+::RightButton"));
            auto press = [&](Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
                QMouseEvent down(QEvent::MouseButtonPress, p, global, Qt::RightButton,
                                 Qt::RightButton, modifiers);
                QApplication::sendEvent(view->viewport(), &down);
            };
            auto release = [&] {
                QContextMenuEvent menu(QContextMenuEvent::Mouse, p, global);
                QApplication::sendEvent(view->viewport(), &menu);
            };
            press();
            release();
            release();
            QCOMPARE(clicked.size(), 1);
            press(Qt::ControlModifier);
            QCOMPARE(clicked.size(), 2);
            release();
            QCOMPARE(clicked.size(), 2);
            for (bool right : {false, true}) {
                if (right)
                    press();
                for (int direction : {120, -120}) {
                    QWheelEvent event(p, view->viewport()->mapToGlobal(p), {}, QPoint(0, direction),
                                      right ? Qt::RightButton : Qt::NoButton,
                                      right ? Qt::NoModifier : Qt::ControlModifier, Qt::NoScrollPhase, false);
                    QApplication::sendEvent(view->viewport(), &event);
                    QVERIFY(event.isAccepted());
                    if (direction > 0)
                        QVERIFY(page.scale() > before);
                }
                QCOMPARE(page.scale(), before);
            }
            release();
            QCOMPARE(clicked.size(), 2); // A right-button wheel gesture consumes the click.
            return;
        }

        const auto middle = [&] {
            const auto rect = page.bounds();
            const auto p = view->mapToScene(view->viewport()->rect().center()) - rect.topLeft();
            return QPointF(p.x() / rect.width(), p.y() / rect.height());
        };
        QTRY_VERIFY2_WITH_TIMEOUT(QLineF(middle(), QPointF(0.5, 0.5)).length() < 0.003,
                                  qPrintable(QString("center %1, %2").arg(middle().x()).arg(middle().y())), 1000);
        action("actionZoomIn")->trigger();
        view->horizontalScrollBar()->setValue(170);
        view->verticalScrollBar()->setValue(105);
        const auto point = middle();
        for (auto *id : {"actionZoomIn", "actionZoomIn", "actionZoomOut", "actionZoomOut"}) {
            action(id)->trigger();
            QTRY_VERIFY2_WITH_TIMEOUT(QLineF(middle(), point).length() < 0.003,
                                      qPrintable(QString("center drift %1, %2")
                                                 .arg(middle().x() - point.x()).arg(middle().y() - point.y())), 1000);
        }
    }


    void fileDialogFormats()
    {
        const auto initial = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        const auto restore = qScopeGuard([&] { QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, initial); });
        QStringList filters;
        QTimer::singleShot(0, this, [&] {
            auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            if (dialog) {
                filters = dialog->nameFilters();
                dialog->reject();
            }
        });
        action("actionOpenFolder")->trigger();
        QCOMPARE(filters.size(), 3);
        const auto patterns = [](const QString &filter) {
            return filter.section('(', 1).section(')', 0, 0).split(' ', Qt::SkipEmptyParts);
        };
        const auto images = patterns(filters[1]);
        const auto archives = patterns(filters[2]);
        auto supported = QImageReader::supportedImageFormats();
        supported << "jif" << "jfif" << "jfi";
        for (const auto &ext : supported) {
            const auto pattern = "*." + QString::fromLatin1(ext);
            QVERIFY2(images.contains(pattern), qPrintable(pattern));
        }
        for (const auto &pattern : images)
            QVERIFY2(ImageFormats::isImage(pattern), qPrintable(pattern));
        for (const auto &ext : IFileLoader::archiveExtensions())
            QVERIFY2(archives.contains("*." + ext), qPrintable(ext));
        QCOMPARE(archives.size(), IFileLoader::archiveExtensions().size());
        measurements["imageFilters"] = QJsonArray::fromStringList(images);
    }

    void catalogFileSuffixes()
    {
        QVERIFY(!ImageFormats::isImage("folder/notjpg"));
        QVERIFY(ImageFormats::hint("textjpg").isEmpty());
        QVERIFY(!ImageFormats::hasRawMetadata("testDNG"));
        QVERIFY(ImageFormats::isImage("cover.JFIF"));
        QCOMPARE(ImageFormats::hint("cover.JIF"), QByteArray("jpg"));
    }

    void fileAssociationFormats()
    {
        const auto previous = FileAssocDialog::RegFormat;
        FileAssocDialog::RegFormat = QSettings::IniFormat;
        const auto restore = qScopeGuard([&] { FileAssocDialog::RegFormat = previous; });
        FileAssocDialog dialog;
        dialog.selectAllFormats();
        const auto selected = dialog.enumrateFormats();
        for (auto type : {"Dds", "Apng", "Tga", "WebP"}) {
            const bool available = QImageReader::supportedImageFormats().contains(QByteArray(type).toLower());
            QCOMPARE(selected.contains(type), available);
        }
        QCOMPARE(selected.contains("RawNicon"), QImageReader::supportedImageFormats().contains("nef"));
        QCOMPARE(selected.contains("RawCanon"), QImageReader::supportedImageFormats().contains("cr2")
                 || QImageReader::supportedImageFormats().contains("crw"));
    }

    void selectAssociations()
    {
        // All three QSettings stores are ordinary files in the disposable profile.
        const auto previous = FileAssocDialog::RegFormat;
        FileAssocDialog::RegFormat = QSettings::IniFormat;
        const auto restore = qScopeGuard([&] { FileAssocDialog::RegFormat = previous; });
        const QString software = "HKEY_CURRENT_USER\\Software\\";
        QSettings settings(software + "QuickViewer", QSettings::IniFormat);
        QSettings classes(software + "Classes", QSettings::IniFormat);
        QSettings registered(software + "RegisteredApplications", QSettings::IniFormat);
        for (auto *store : {&settings, &classes, &registered})
            QVERIFY(QDir::fromNativeSeparators(store->fileName()).startsWith(root() + '/'));
        settings.setValue("unrelated", "keep");
        classes.setValue("OtherProgram/name", "keep");
        registered.setValue("OtherProgram", "keep");
        FileAssocDialog dialog;
        QVERIFY(dialog.registEntries({"Jpeg", "Png"}));
        QCOMPARE(settings.value("Capabilities/FileAssociations/.jpg").toString(), QString("QuickViewer.AssocFile.Jpeg"));
        QCOMPARE(settings.value("Capabilities/FileAssociations/.png").toString(), QString("QuickViewer.AssocFile.Png"));
        QVERIFY(registered.contains("QuickViewer"));
        QVERIFY(dialog.registEntries({"Jpeg"}));
        QVERIFY(!settings.contains("Capabilities/FileAssociations/.png"));
        QVERIFY(!classes.childGroups().contains("QuickViewer.AssocFile.Png"));
        FileAssocDialog reopened;
        QCOMPARE(reopened.enumrateFormats(), QStringList{"Jpeg"});
        QVERIFY(dialog.registEntries({}));
        QVERIFY(!registered.contains("QuickViewer"));
        QVERIFY(!classes.childGroups().contains("QuickViewer.AssocFile.Jpeg"));
        QVERIFY(!settings.childGroups().contains("Capabilities"));
        QCOMPARE(settings.value("unrelated").toString(), QString("keep"));
        QCOMPARE(classes.value("OtherProgram/name").toString(), QString("keep"));
        QCOMPARE(registered.value("OtherProgram").toString(), QString("keep"));
    }

    void fileMetadataSize_data()
    {
        QTest::addColumn<QString>("suffix");
        for (auto extension : {"jpg", "JPEG", "Jif", "jfif", "JFI"})
            QTest::newRow(extension) << QString::fromLatin1(extension);
    }

    void fileMetadataSize()
    {
        QFETCH(QString, suffix);
        const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(folder.mkpath("."));
        const QString file = "camera." + suffix;
        QVERIFY(writeBytes(folder.filePath(file), taggedJpeg(6)));
        VolumeManager volume(std::make_unique<FileLoaderDirectory>(nullptr, folder.path()), volumeOptions());
        QvImageMetadata metadata(&volume, file);
        QCOMPARE(metadata.getDimension(), QSize(64, 96));
        QCOMPARE(metadata.getDimension(), QSize(64, 96));
    }

    void spreadPageLifetime()
    {
        PageManager pages(nullptr, qApp->profile(), *qApp->bookshelfManager());
        ImageView display;
        display.setPageManager(&pages);
        QImage source(12, 16, QImage::Format_RGB32);
        source.fill(Qt::cyan);
        display.addImage(ImageContent(source, "second", source.size(), 0), true);
        QPointer<const PageContent> saved = &display.pages()[0];
        QSignalSpy destroyed(saved, &QObject::destroyed);
        display.addImage(ImageContent(source, "first", source.size(), 0), false);
        QCOMPARE(display.pages().size(), 2);
        QCOMPARE(destroyed.count(), 0);
        QCOMPARE(saved.data(), &display.pages()[1]);
        QCOMPARE(display.scene()->items().size(), 2);
        display.clearImages();
        QCOMPARE(destroyed.count(), 1);
        QVERIFY(!saved);
        QVERIFY(display.scene()->items().isEmpty());
    }

    void finiteAnimation()
    {
        QFile looping(root() + "/fixtures/animation/cycle.gif");
        QVERIFY(looping.open(QIODevice::ReadOnly));
        QByteArray gif = looping.readAll();
        // Remove the repeat extension from our generated two-frame fixture.
        const auto repeat = QByteArray::fromHex("21ff0b4e45545343415045322e300301000000");
        QVERIFY(gif.contains(repeat));
        gif.replace(repeat, QByteArray());
        // Allow time to sample the first frame even on a busy test machine.
        gif.replace(QByteArray::fromHex("21f904000a00"), QByteArray::fromHex("21f904001e00"));
        const QDir folder(liveFolders.filePath(QTest::currentTestFunction()));
        QVERIFY(folder.mkpath("."));
        const auto file = folder.filePath("play-once.gif");
        QVERIFY(writeBytes(file, gif));
        QImageReader reader(file);
        QCOMPARE(reader.imageCount(), 2);
        QCOMPARE(reader.loopCount(), 0);
        window->loadVolume(file);
        QTRY_VERIFY(view->pages().size() == 1 && view->pages().front().image().path == "play-once.gif");
        QPointer<QMovie> movie = view->pages().front().image().animation.data();
        QVERIFY(movie);
        QCOMPARE(movie->currentFrameNumber(), 0);
        QCOMPARE(center(), QColor(Qt::red));
        QTRY_COMPARE_WITH_TIMEOUT(movie->state(), QMovie::NotRunning, 1500);
        QCOMPARE(movie->currentFrameNumber(), 1);
        QTRY_COMPARE(center(), QColor(Qt::blue));
        window->loadVolume(page(5));
        QTRY_COMPARE(center(), pageColor(5));
        QTRY_VERIFY(!movie);
    }

    void sliderStyleLifetime()
    {
        QPointer<QStyle> shared = qApp->style();
        QObject *owner = shared->parent();
        for (int i = 0; i < 3; ++i) {
            QPointer<QStyle> local;
            {
                PageSlider slider(nullptr);
                slider.setOrientation(Qt::Horizontal);
                slider.setLayoutDirection(Qt::LeftToRight);
                slider.setRange(0, 100);
                slider.resize(400, 40);
                local = slider.style();
                QVERIFY(local != shared);
                QCOMPARE(shared->parent(), owner);
                QTest::mouseClick(&slider, Qt::LeftButton, Qt::NoModifier, QPoint(300, 20));
                QVERIFY(slider.value() > 65 && slider.value() < 85);
                QTest::mouseClick(&slider, Qt::RightButton, Qt::NoModifier, QPoint(100, 20));
                QVERIFY(slider.value() > 15 && slider.value() < 35);
            }
            QVERIFY(local.isNull());
            QVERIFY(shared && qApp->style() == shared);
        }
    }

    void optionsLifetime()
    {
        QVERIFY(QThreadPool::globalInstance()->waitForDone(15000));
        const auto initial = qApp->profile().window.statusFormat;
#ifdef _DEBUG
        _CrtMemState before{}, after{};
        constexpr int rounds = 32;
#else
        constexpr int rounds = 3;
#endif
        for (int i = 0; i < rounds; ++i) {
            QPointer<QLabel> preview;
            {
                OptionsDialog dialog(window);
                auto *custom = dialog.findChild<QRadioButton *>("radioButtonStatusBarUserDefined");
                auto *edit = dialog.findChild<QLineEdit *>("lineEditStatusBarUserStyle");
                preview = dialog.findChild<QLabel *>("labelStatusBarSample");
                QVERIFY(custom && edit && preview);
                custom->click();
                edit->setText("%n %s %m %2| %s %m");
                dialog.resetStatusbarSample();
                QCOMPARE(preview->text(), QString("11-12/20 1000x1200 50% | 1000x1200 50%"));
                dialog.reject();
            }
            QVERIFY(!preview);
            QCOMPARE(qApp->profile().window.statusFormat, initial);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
#ifdef _DEBUG
            if (i + 1 == rounds / 2)
                _CrtMemCheckpoint(&before);
#endif
        }
#ifdef _DEBUG
        // Process-wide counts also include Qt's lazy style and font caches.
        _CrtMemCheckpoint(&after);
        qInfo() << "Options second-half heap delta (blocks, bytes)"
                << qint64(after.lCounts[_NORMAL_BLOCK]) - qint64(before.lCounts[_NORMAL_BLOCK])
                << qint64(after.lSizes[_NORMAL_BLOCK]) - qint64(before.lSizes[_NORMAL_BLOCK]);
        QVERIFY(_CrtCheckMemory());
#endif
    }

    void slideshowLifetime()
    {
        window->loadVolume(page(3));
        QTRY_COMPARE(center(), pageColor(3));
        QVERIFY(!view->isSlideShow());
        bool activeOnStart = false;
        QObject observer;
        connect(view, &ImageView::slideShowStarted, &observer, [&] {
            activeOnStart = view->isSlideShow();
        });
        auto stop = qScopeGuard([&] {
            if (view->isSlideShow())
                view->toggleSlideShow();
        });
        const auto initial = view->findChildren<QTimer *>(Qt::FindDirectChildrenOnly);
        view->toggleSlideShow();
        QVERIFY(activeOnStart);
        QPointer<QTimer> timer;
        for (auto *child : view->findChildren<QTimer *>(Qt::FindDirectChildrenOnly)) {
            if (!initial.contains(child) && child->isActive())
                timer = child;
        }
        QVERIFY(timer);
        QCOMPARE(timer->interval(), qApp->profile().slideshow.intervalMs);
        action("actionNextPage")->trigger();
        QTRY_COMPARE(center(), pageColor(4));
        QVERIFY(!view->isSlideShow());
        QTRY_VERIFY(!timer);
    }


    void changeSlideshowOrder()
    {
        window->loadVolume(page(3));
        QTRY_COMPARE(center(), pageColor(3));
        auto *pages = window->findChild<PageManager *>();
        QVERIFY(pages);
        const auto random = qApp->profile().slideshow.random;
        auto restore = qScopeGuard([&] {
            pages->onSlideShowStopped();
            qApp->profile().slideshow.random = random;
        });
        qApp->profile().slideshow.random = true;
        pages->onSlideShowStarted();
        QVERIFY(pages->nextPage());
        QCOMPARE(pages->currentPage(), 1);
        qApp->profile().slideshow.random = false;
        pages->onSlideShowStopped();
        QCOMPARE(pages->currentPage(), 0);
        QTRY_COMPARE(center(), pageColor(0));
        QVERIFY(pages->nextPage());
        QTRY_COMPARE(center(), pageColor(1));

        // Enabling random order is a preference for the next slideshow.
        pages->onSlideShowStarted();
        qApp->profile().slideshow.random = true;
        pages->onSlideShowStopped();
        QCOMPARE(pages->currentPage(), 1);
    }

    void touchNavigation_data()
    {
        QTest::addColumn<bool>("rtl");
        QTest::newRow("left-to-right") << false;
        QTest::newRow("right-to-left") << true;
    }

    void touchNavigation()
    {
        QFETCH(bool, rtl);
        const auto original = qApp->profile().view.rightToLeft;
        const auto restore = qScopeGuard([&] { qApp->profile().view.rightToLeft = original; });
        qApp->profile().view.rightToLeft = rtl;
        window->loadVolume(page(6));
        QTRY_COMPARE(center(), pageColor(6));
        auto *device = QTest::createTouchDevice();
        auto *area = view->viewport();
        const int y = area->height() * 9 / 10;
        const QPoint start(area->width() * 2 / 3, y);
        const QPoint end(area->width() / 3, y);
        QSignalSpy left(action("actionTurnPageOnLeft"), &QAction::triggered);
        QSignalSpy right(action("actionTurnPageOnRight"), &QAction::triggered);
        auto swipe = QTest::touchEvent(area, device, false);
        swipe.press(0, start, area).commit();
        swipe.move(0, end, area).commit();
        swipe.release(0, end, area).commit();
        QCOMPARE(right.count(), 1);
        QTRY_COMPARE(center(), pageColor(rtl ? 5 : 7));

        // A tap after a swipe cannot reuse the previous drag distance.
        swipe.press(0, start, area).commit();
        swipe.move(0, start + QPoint(1, 0), area).commit();
        swipe.release(0, start, area).commit();
        QCOMPARE(right.count(), 1);
        QCOMPARE(left.count(), 0);

        swipe.press(0, end, area).commit();
        swipe.move(0, QPoint(area->width() / 2, y), area).commit();
        swipe.release(0, start, area).commit();
        QCOMPARE(left.count(), 1);
        QTRY_COMPARE(center(), pageColor(6));
    }


    void touchPinch()
    {
        window->loadVolume(page(6));
        QTRY_COMPARE(center(), pageColor(6));
        auto *device = QTest::createTouchDevice();
        auto *area = view->viewport();
        const auto initial = view->transform();
        const auto reset = qScopeGuard([&] { view->setTransform(initial); });
        const QPoint center = area->rect().center();
        const QPoint a = center - QPoint(30, 0), b = center + QPoint(30, 0);
        const QPoint c = center - QPoint(60, 0), d = center + QPoint(60, 0);
        auto touch = QTest::touchEvent(area, device, false);
        // Coincident touch points have no initial distance for scaling.
        touch.press(0, center, area).press(1, center, area).commit();
        touch.move(0, c, area).move(1, d, area).commit();
        touch.release(0, c, area).release(1, d, area).commit();
        QCOMPARE(view->transform(), initial);
        for (const bool cancel : {true, false}) {
            touch.press(0, a, area).press(1, b, area).commit();
            touch.move(0, c, area).move(1, d, area).commit();
            QCOMPARE(view->transform().m11(), initial.m11() * 2);
            if (cancel) {
                QTouchEvent event(QEvent::TouchCancel, device);
                QCoreApplication::sendEvent(view, &event);
            }
            touch.release(0, c, area).release(1, d, area).commit();
            QCOMPARE(view->transform().m11(), initial.m11() * (cancel ? 1 : 2));
        }
        // Two separate two-finger taps reset an existing pinch.
        for (int i = 0; i < 2; ++i) {
            touch.press(0, a, area).press(1, b, area).commit();
            touch.release(0, a, area).release(1, b, area).commit();
            QCOMPARE(view->transform().m11(), initial.m11() * (i ? 1 : 2));
        }
    }

    void closeWithDetachedPanel()
    {
        // Keep this last. Closing the main window should retire independent
        // panels without losing the choice to reopen them next session.
        QApplication::setQuitOnLastWindowClosed(false);
        window->createFolderWindow(false, root());
        QPointer<FolderWindow> pane;
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *folder = qobject_cast<FolderWindow *>(widget))
                pane = folder;
        }
        QVERIFY(pane && pane->isVisible());
        const auto width = qApp->profile().folder.width;
        pane->resize(width + 53, 360);
        QCoreApplication::processEvents();
        const int dockedWidth = qApp->profile().folder.width;
        QVERIFY(window->close());
        QVERIFY(!pane || !pane->isVisible());
        QTRY_VERIFY(!pane);
        QCOMPARE(dockedWidth, width);
        QCOMPARE(qApp->profile().window.startupPanel, qvEnums::FolderStartup);
    }

    void cleanupTestCase()
    {
        measurements["endSession"] = processSample();
        QVERIFY(writeBytes("viewer.json", QJsonDocument(measurements).toJson()));
    }
};

static void startVerification()
{
    if (qEnvironmentVariableIsSet("QV_TEST_RESTART")) {
        auto *app = QCoreApplication::instance();
        app->installEventFilter(new FirstShowObserver(app));
    }
    QTimer::singleShot(0, [] {
        if (qEnvironmentVariable("QV_TEST_VIEWER") != root() || QDir::currentPath() != root())
            qFatal("Run only in a disposable verification directory");
        ViewerTest test;
        QStringList args{"viewer", "-o", "viewer.xml,xml", "-o", "-,txt"};
        if (qEnvironmentVariableIsSet("QV_TEST_RESTART"))
            args << "restartSession";
        else if (qEnvironmentVariableIntValue("QV_TEST_HANDOFF") == 1)
            args << "fixtures" << "readingProgress" << "idleSingleInstance";
        const int status = QTest::qExec(&test, args);
        QApplication::setQuitOnLastWindowClosed(false);
        QApplication::closeAllWindows();
        writeBytes("closed.json", QJsonDocument(processSample()).toJson());
        QCoreApplication::exit(status);
    });
}
Q_COREAPP_STARTUP_FUNCTION(startVerification)

#include "tst_viewer.moc"
