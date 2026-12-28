#ifndef TIMEORDERDCACHE_H
#define TIMEORDERDCACHE_H

#include <QtCore>
#include <QtConcurrent>

template <typename Key, typename T>
class TimeOrderdCache
{
public:
    TimeOrderdCache(int maxsize=30) : m_maxSize(qMax(1, maxsize)) {}

    void insert(const Key &key, T object) {
//        qDebug("add cached: %d", key);
        checkShouldBeInserted(key);
        insertNoChecked(key, object);
    }
    void insertNoChecked(const Key &key, T object) {
        if (m_cache.contains(key))
            trash(m_cache.take(key));
        m_cache.insert(key, object);
        while(size() > m_maxSize) {
            Key last = m_newerOrders.takeLast();
    //            qDebug("remove cached: %d", last);
            trash(m_cache.take(last));
        }
    }
    void remove(const Key& key) {
        if(m_newerOrders.contains(key)) {
            m_newerOrders.removeOne(key);
            trash(m_cache.take(key));
        }
    }

    bool checkShouldBeInserted(const Key& key) {
        bool contains = m_newerOrders.contains(key);
        if(contains)
            m_newerOrders.removeOne(key);
        m_newerOrders.push_front(key);
        return !contains;
    }
    void retain(const Key& key) {
        if(m_newerOrders.contains(key)) {
            m_newerOrders.removeOne(key);
            m_newerOrders.push_front(key);
        }
    }

    int size() const { return m_cache.size(); }
    int count() const { return m_cache.size(); }
    bool empty() const { return m_cache.empty(); }
    bool contains(const Key &key) const { return m_cache.contains(key); }
    T& object(const Key &key) { return m_cache[key]; }
    QList<Key> keys() const { return m_newerOrders; }
    void clear() {
        foreach(const Key& key, m_cache.keys()) {
            trash(m_cache.take(key));
        }
        m_cache.clear();
        m_newerOrders.clear();
    }
    virtual void trash(T ) {
    }


protected:
    QMap<Key, T> m_cache;
    QList<Key> m_newerOrders;
    int m_maxSize;
};

template <typename Key, class T>
class TimeOrderdCachePtr : public TimeOrderdCache<Key, T*>
{
public:
     TimeOrderdCachePtr(int maxsize=30)
         : TimeOrderdCache<Key, T*>(maxsize){}
    void trash(T* oldest) {
        delete oldest;
    }
};

template <typename Key, class T>
class TimeOrderdCacheFuture : public TimeOrderdCache<Key, QFuture<T> >
{
public:
     TimeOrderdCacheFuture(int maxsize, bool waitOnEviction)
        : TimeOrderdCache<Key, QFuture<T>>(maxsize), m_waitOnEviction(waitOnEviction) {}
    void trash(QFuture<T> oldest) override {
        // Archive jobs use the volume's shared reader. Directory jobs
        // own their paths and can finish without holding up navigation.
        if (m_waitOnEviction)
            oldest.waitForFinished();
    }

private:
    bool m_waitOnEviction;
};


template <typename Key, class T>
class TimeOrderdCacheFuturePtr : public TimeOrderdCache<Key, QFuture<T*> >
{
public:
     TimeOrderdCacheFuturePtr(int maxsize=30)
         : TimeOrderdCache<Key, QFuture<T*> >(maxsize){}
    ~TimeOrderdCacheFuturePtr() { clear(); }

    void trash(QFuture<T*> oldest) override {
        if (oldest.isFinished()) {
            delete oldest.result();
            return;
        }
        // Keep navigation responsive while the cover is still loading. Both
        // normal completion and shutdown release the result on the owner thread.
        auto *watcher = new QFutureWatcher<T*>;
        m_pending.insert(watcher);
        QObject::connect(watcher, &QFutureWatcherBase::finished, watcher, [this, watcher] {
            m_pending.remove(watcher);
            delete watcher->result();
            watcher->deleteLater();
        });
        watcher->setFuture(oldest);
    }

    void clear() {
        TimeOrderdCache<Key, QFuture<T*>>::clear();
        for (auto *watcher : std::as_const(m_pending)) {
            watcher->waitForFinished();
            delete watcher->result();
            delete watcher;
        }
        m_pending.clear();
    }

private:
    QSet<QFutureWatcher<T*>*> m_pending;
};

#endif // TIMEORDERDCACHE_H
