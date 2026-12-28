// Opt-in driver linked only into tst_viewer. Exercise the normal application
// entry point and keep all files beside a disposable copy of the test binary.
#include <QDialogButtonBox>
#include <QFile>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

#include "mainwindow.h"
#include "qvapplication.h"
#include "thumbnailmanager.h"

namespace {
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
    return QColor(32 + index * 9, 176 - index * 5, 64 + (index * 17) % 147);
}

bool writeBytes(const QString &name, const QByteArray &data)
{
    QFile file(name);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}
}

class ViewerTest : public QObject
{
    Q_OBJECT

    MainWindow *window = nullptr;
    ImageView *view = nullptr;
    int paints = 0;
    QJsonObject measurements;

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
                before = paints;
            }
            QThread::usleep(250);
        }
        qWarning() << "Expected page" << index << pageColor(index) << "got" << center()
                   << window->windowTitle();
        return -1;
    }

private slots:
    void initTestCase()
    {
        for (auto *widget : QApplication::topLevelWidgets()) {
            if (auto *main = qobject_cast<MainWindow *>(widget))
                window = main;
        }
        QVERIFY(window);
        view = window->findChild<ImageView *>();
        QVERIFY(view);
        QVERIFY(QFileInfo::exists(root() + "/database/thumbnail.sqlite3.db"));
        QCOMPARE(QFileInfo(qApp->CatalogDatabasePath()).absolutePath(), root() + "/database");
        view->viewport()->installEventFilter(this);
        window->resize(1024, 740);
        QTRY_VERIFY(window->isVisible());
        if (action("actionShowFolder")->isChecked())
            action("actionShowFolder")->trigger();
        qApp->setTitleTextFormat("%p");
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

    void navigation()
    {
        int before = paints;
        QElapsedTimer clock;
        clock.start();
        window->loadVolume(page(0));
        const double open = waitForPage(0, before, clock);
        QVERIFY(open >= 0);
        measurements["openMs"] = open;
        QVERIFY(window->grab().save("viewer.png"));

        QJsonArray forward, reverse;
        for (int i = 1; i <= 38; ++i) {
            const int pageNumber = i <= 19 ? i : 38 - i;
            before = paints;
            clock.restart();
            action(i <= 19 ? "actionNextPage" : "actionPrevPage")->trigger();
            const double ms = waitForPage(pageNumber, before, clock);
            QVERIFY2(ms >= 0, qPrintable(QString::number(pageNumber)));
            (i <= 19 ? forward : reverse).append(ms);
        }
        measurements["forwardMs"] = forward;
        measurements["reverseMs"] = reverse;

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
        action("actionZoomIn")->trigger();
        QTRY_VERIFY(view->viewport()->grab().toImage() != upright);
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
        QTRY_VERIFY(qApp->DualView());
        QTRY_VERIFY(view->scene()->items().size() >= 2);
        QVERIFY(window->grab().save("dual.png"));
        action("actionDualView")->trigger();
        QTRY_VERIFY(!qApp->DualView());
        action("actionFullscreen")->trigger();
        QTRY_VERIFY(window->isFullScreen());
        action("actionFullscreen")->trigger();
        QTRY_VERIFY(!window->isFullScreen());
    }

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
        auto *pool = QThreadPool::globalInstance();
        const int threads = pool->maxThreadCount();
        pool->setMaxThreadCount(3);
        const auto restoreThreads = qScopeGuard([&] { pool->setMaxThreadCount(threads); });
        QElapsedTimer clock;
        clock.start();
        auto *watcher = manager->createCatalogAsync({request});
        QSignalSpy finished(watcher, &QFutureWatcherBase::finished);
        QVERIFY(watcher->isFinished() || finished.wait(15000));
        const auto results = watcher->result();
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
            const auto color = cover.pixelColor(cover.rect().center());
            QVERIFY(qAbs(color.red() - pageColor(index).red()) <= 3);
            seen.insert(index);
        }
        QCOMPARE(seen.size(), books);
        measurements["catalogMs"] = elapsed;
        measurements["volumes"] = volumes.size();
    }

    void readingProgress()
    {
        QElapsedTimer clock;
        clock.start();
        const int before = paints;
        window->loadVolume(page(4));
        QVERIFY(waitForPage(4, before, clock) >= 0);
        action("actionNextPage")->trigger();
        QTRY_COMPARE(center(), pageColor(5));
        qApp->bookshelfManager()->save();
        const auto loaded = BookProgressManager::initializeAsync();
        const auto key = QFileInfo(page(5)).absolutePath();
        QVERIFY(loaded.contains(key));
        QCOMPARE(loaded.value(key).Current, 5);
        QCOMPARE(loaded.value(key).Pages, 20);
    }

    void cleanupTestCase()
    {
        QVERIFY(writeBytes("viewer.json", QJsonDocument(measurements).toJson()));
    }
};

static void startVerification()
{
    QTimer::singleShot(0, [] {
        if (qEnvironmentVariable("QV_TEST_VIEWER") != root() || QDir::currentPath() != root())
            qFatal("Run only in a disposable verification directory");
        ViewerTest test;
        const int status = QTest::qExec(&test, QStringList{"viewer", "-o", "viewer.xml,xml", "-o", "-,txt"});
        QApplication::setQuitOnLastWindowClosed(false);
        QApplication::closeAllWindows();
        QCoreApplication::exit(status);
    });
}
Q_COREAPP_STARTUP_FUNCTION(startVerification)

#include "tst_viewer.moc"
