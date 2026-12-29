#pragma once

#include <QFutureWatcher>
#include <QSet>
#include <QStringList>
#include <algorithm>

// Page windows are small. Keep the key and its work together in recency order.
// Reading a result does not promote it. Only a prefetch or selection does.
template<class T>
class FutureCache
{
    Q_DISABLE_COPY_MOVE(FutureCache)
public:
    explicit FutureCache(int limit, bool waitOnEviction)
        : m_limit(qMax(1, limit)), m_wait(waitOnEviction) {}
    virtual ~FutureCache() { clear(); }

    int capacity() const { return m_limit; }
    bool contains(const QString &key) const { return find(key) != m_entries.cend(); }

    QFuture<T> value(const QString &key) const {
        const auto it = find(key);
        return it == m_entries.cend() ? QFuture<T>() : it->job;
    }
    QStringList keys() const {
        QStringList result;
        for (const auto &entry : m_entries)
            result.append(entry.key);
        return result;
    }
    bool retain(const QString &key) {
        const auto it = find(key);
        if (it == m_entries.cend())
            return false;
        m_entries.move(it - m_entries.cbegin(), 0);
        return true;
    }
    void insert(const QString &key, QFuture<T> job) {
        remove(key);
        m_entries.prepend(Entry{key, std::move(job)});
        if (m_entries.size() > m_limit)
            discard(m_entries.takeLast().job);
    }
    void remove(const QString &key) {
        const auto it = find(key);
        if (it != m_entries.cend())
            discard(m_entries.takeAt(it - m_entries.cbegin()).job);
    }
    void clear() {
        while (!m_entries.isEmpty())
            discard(m_entries.takeLast().job);
    }

private:
    struct Entry { QString key; QFuture<T> job; };
    QList<Entry> m_entries;
    const int m_limit;
    const bool m_wait;
    auto find(const QString &key) const {
        return std::find_if(m_entries.cbegin(), m_entries.cend(),
                            [&](const Entry &entry) { return entry.key == key; });
    }
    virtual void discard(QFuture<T> job) {
        // QtConcurrent skips a cancelled job that hasn't started. A running
        // read can finish normally. Archive jobs still borrow the volume.
        if (!job.isFinished())
            job.cancel();
        if (m_wait)
            job.waitForFinished();
    }
};

// The cache takes ownership of all completed and pending volume results.
// Dispose of a late result on the owner's thread, even during shutdown.
template<class T>
class OwnedFutureCache final : public FutureCache<T *>
{
public:
    explicit OwnedFutureCache(int limit) : FutureCache<T *>(limit, false) {}
    ~OwnedFutureCache() override { clear(); }

    void clear() {
        FutureCache<T *>::clear();
        for (auto *watcher : std::as_const(m_pending)) {
            watcher->waitForFinished();
            delete watcher->result();
            delete watcher;
        }
        m_pending.clear();
    }

private:
    QSet<QFutureWatcher<T *> *> m_pending;
    void discard(QFuture<T *> job) override {
        if (job.isFinished()) {
            delete job.result();
            return;
        }
        auto *watcher = new QFutureWatcher<T *>;
        m_pending.insert(watcher);
        QObject::connect(watcher, &QFutureWatcherBase::finished, watcher, [this, watcher] {
            m_pending.remove(watcher);
            delete watcher->result();
            watcher->deleteLater();
        });
        watcher->setFuture(job);
    }
};
