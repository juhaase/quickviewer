#include "tst_viewer.h"
#include "viewertrace.h"
#include "pixelrows.h"
#include "volumemanagerbuilder.h"
#include <algorithm>
#include <map>
#include <mutex>

using namespace ViewerFixtures;

namespace ViewerTrace {
struct Counter {
    std::mutex lock;
    int active = 0;
    struct {
        int calls = 0, peak = 0;
        qint64 nanoseconds = 0, longest = 0;
    } sample;
};

static std::mutex registry;
static std::map<QString, Counter> counters;

Counter &counter(const char *name)
{
    // One registration per call site. References survive new registrations.
    const std::lock_guard lock(registry);
    return counters[QString::fromLatin1(name)];
}

Scope::Scope(Counter &counter) : m_counter(counter)
{
    const std::lock_guard lock(counter.lock);
    counter.sample.peak = std::max(counter.sample.peak, ++counter.active);
    m_clock.start();
}

Scope::~Scope()
{
    const auto ns = m_clock.nsecsElapsed();
    const std::lock_guard lock(m_counter.lock);
    --m_counter.active;
    ++m_counter.sample.calls;
    m_counter.sample.nanoseconds += ns;
    m_counter.sample.longest = std::max(m_counter.sample.longest, ns);
}

QJsonObject take()
{
    // Account for an in-flight operation in the interval where it finishes.
    QJsonObject rows;
    const std::lock_guard lock(registry);
    for (auto &[name, value] : counters) {
        const std::lock_guard sampleLock(value.lock);
        const auto data = std::exchange(value.sample, decltype(value.sample){});
        value.sample.peak = value.active;
        if (data.calls)
            rows[name] = QJsonObject{{"calls", data.calls}, {"totalNs", data.nanoseconds},
                                     {"maxNs", data.longest}, {"peak", data.peak}};
    }
    return rows;
}
}

void ViewerTest::recordStages(const QString &name)
{
    stages[name] = ViewerTrace::take();
}

void ViewerTest::cleanup()
{
    if (!functionalOnly)
        recordStages(QString::fromLatin1(QTest::currentTestFunction()));
}

void ViewerTest::profileSources()
{
    if (functionalOnly)
        QSKIP("Profiling requires a measured run");
    // Open real books with the normal prefetcher. Include archive enumeration,
    // serialized reads and frame validation.
    const auto books = QFileInfo(qEnvironmentVariable("QV_TEST_ZIP")).dir();
    for (const auto &name : {QStringLiteral("pages.cbz"), QStringLiteral("pages.7z")}) {
        int before = paints;
        QElapsedTimer clock;
        clock.start();
        window->loadVolume(books.filePath(name));
        QVERIFY(waitForPage(1, before, clock) >= 0);
        QJsonArray turns;
        for (int i = 2; i <= 12; ++i) {
            before = paints;
            clock.restart();
            action("actionNextPage")->trigger();
            const auto time = waitForPage(i, before, clock);
            QVERIFY(time >= 0);
            turns.append(time);
        }
        measurements["turns/" + name] = turns;
        recordStages(name);
    }

    // Exercise both packed formats and the viewer's high quality CPU path.
    measurements["pixelRows"] = &QZimg::pixelRows() == &QZimg::portableRows ? "portable" : "avx2";
    const QImage alpha("fixtures/formats/large.png");
    QVERIFY(!alpha.isNull());
    QJsonObject hashes;
    for (const auto &source : {alpha, alpha.convertToFormat(QImage::Format_RGB32)}) {
        const auto name = source.hasAlphaChannel() ? QStringLiteral("alpha") : QStringLiteral("opaque");
        QJsonArray samples;
        for (int trial = 0; trial < 5; ++trial) {
            QElapsedTimer clock;
            clock.start();
            const auto result = FittedRaster::scale(source, {source.cacheKey(), {1440, 1080}, qvEnums::CpuBicubic});
            samples.append(clock.nsecsElapsed() / 1e6);
            QCOMPARE(result.size(), QSize(1440, 1080));
            const auto color = result.pixelColor(720, 540);
            QVERIFY(qAbs(color.red() - 31) <= 2 && qAbs(color.green() - 98) <= 2 && qAbs(color.blue() - 220) <= 2);
            QCOMPARE(color.alpha(), source.hasAlphaChannel() ? 127 : 255);
            const QByteArrayView data(reinterpret_cast<const char *>(result.constBits()), result.sizeInBytes());
            const auto hash = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
            if (trial)
                QCOMPARE(hash, hashes[name].toString());
            else
                hashes[name] = hash;
        }
        measurements["scale/" + name] = samples;
        recordStages(name);
    }

    measurements["resizing"] = hashes;

    // Compare overlapping decode work with the serial decode table. Keep
    // names and bytes local. Match concurrency to the viewer's page cache.
    const auto options = volumeOptions();
    const auto batch = [&](const QString &type, const QDir &dir, QStringList files) {
        QList<QFuture<ImageContent>> jobs;
        QElapsedTimer clock;
        clock.start();
        for (const auto &file : files.mid(0, options.imageLimit)) {
            jobs.append(QtConcurrent::run([decoder = options.decoder, path = dir.filePath(file), file] {
                return decoder.decode(file, FileLoaderDirectory::readFile(path));
            }));
        }
        for (auto &job : jobs)
            QVERIFY(!job.takeResult().pixels.isNull());
        measurements["batch/" + type] = clock.nsecsElapsed() / 1e6;
        recordStages(type);
    };
    const auto heif = qEnvironmentVariable("QV_TEST_HEIF");
    if (!heif.isEmpty())
        batch("heif", QDir(heif), {"example.heic", "example.avif", "RGBA_12__128x128.heif"});
    const auto extra = qEnvironmentVariable("QV_WORKLOAD");
    if (!extra.isEmpty()) {
        const QDir files(extra);
        for (const auto &type : {QStringLiteral("jxl"), QStringLiteral("png")}) {
            const auto names = files.entryList({"*." + type}, QDir::Files, QDir::Name);
            if (!names.isEmpty() && (type != "jxl" || qEnvironmentVariableIntValue("QV_TEST_JXL_ENABLED")))
                batch(type, files, names);
        }
    }
}
