// Opt-in driver linked only into tst_viewer. Exercise the normal application
// entry point and keep all files beside a disposable copy of the test binary.
#include "tst_viewer.h"
#include <QImageReader>
#include <QProcess>
#include <qt_windows.h>
#include <psapi.h>

using namespace ViewerFixtures;

namespace ViewerFixtures {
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

bool makeScrollingFolder(const QDir &folder)
{
    if (!folder.mkpath("."))
        return false;
    for (int i = 0; i < 64; ++i) {
        const auto file = QFileInfo(page(i)).fileName();
        if (!QFile::copy(page(i % 20), folder.filePath(file)))
            return false;
    }
    return true;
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
QByteArray taggedJpeg(int orientation, bool dimensions)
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

static quint64 ticks(FILETIME value)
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

QAction *ViewerTest::action(const char *id) const
{
    auto *item = window->findChild<QAction *>(id);
    if (!item)
        qFatal("Missing action %s", id);
    return item;
}

bool ViewerTest::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Paint && watched == view->viewport())
        ++paints;
    return false;
}

QColor ViewerTest::center() const
{
    QWidget *viewport = view->viewport();
    const QRect sample(viewport->rect().center(), QSize(1, 1));
    return viewport->grab(sample).toImage().pixelColor(0, 0);
}

// Only finish once the event loop has processed a real paint and the
// displayed page agrees with the expected color. Grabbing alone can
// force a synchronous repaint of a frame the viewer hasn't shown yet.
double ViewerTest::waitForPage(int index, int before, QElapsedTimer &clock)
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

void ViewerTest::verifyFileHandoff()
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
        QTRY_VERIFY(window->windowTitle().contains(target.fileName()));
    }
}

// Wait for GUI delivery, since a finished worker can still have catalogCreated queued.
CatalogWatcher *ViewerTest::indexCatalog(ThumbnailManager *manager, const CatalogRecord &request)
{
    auto *job = manager->idleCatalogWatcher();
    if (!job)
        return nullptr;
    QSignalSpy finished(job, &QFutureWatcherBase::finished);
    if (!manager->createCatalogAsync({request}, volumeOptions()) || (finished.isEmpty() && !finished.wait(15000)))
        return nullptr;
    return job;
}

void ViewerTest::init()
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

void ViewerTest::initTestCase()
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
#ifdef QV_PROFILE_VIEWER
    if (!functionalOnly && !qEnvironmentVariableIsEmpty("QV_PROFILE_FOCUS"))
        return;
#endif
    if (qApp->arguments().size() > 1) {
        QElapsedTimer clock;
        clock.start();
        QVERIFY(waitForPage(-1, -1, clock) >= 0);
        measurements["startup"] = processSample();
#ifdef QV_PROFILE_VIEWER
        recordStages("startup");
#endif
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

void ViewerTest::fixtures()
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

void ViewerTest::cleanupTestCase()
{
#ifdef QV_PROFILE_VIEWER
    measurements["stages"] = stages;
#endif
    measurements["endSession"] = processSample();
    QVERIFY(writeBytes("viewer.json", QJsonDocument(measurements).toJson()));
}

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
#ifdef QV_PROFILE_VIEWER
        else if (!qEnvironmentVariableIntValue("QV_FUNCTIONAL_ONLY")) {
            const auto focus = qEnvironmentVariable("QV_PROFILE_FOCUS").toLower();
            if (focus == "display")
                args << "profileDisplay";
            else if (focus == "comparison")
                args << "profileComparison";
            else if (focus == "scale")
                args << "profileScaling";
            else if (focus == "viewport")
                args << "profileViewport";
            else
                args << "fixtures" << "navigation" << "viewActions" << "animation"
                     << "decode" << "catalog" << "profileSources";
        }
#endif
        const int status = QTest::qExec(&test, args);
        QApplication::setQuitOnLastWindowClosed(false);
        QApplication::closeAllWindows();
        writeBytes("closed.json", QJsonDocument(processSample()).toJson());
        QCoreApplication::exit(status);
    });
}
Q_COREAPP_STARTUP_FUNCTION(startVerification)
