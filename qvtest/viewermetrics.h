#pragma once

#include <atomic>
#ifdef QV_PROFILE_VIEWER
#include <QElapsedTimer>
#include <QString>
#endif

// Included only in the verification target. Count requests for the current
// page, excluding speculative reads of its neighbors.
namespace ViewerMetrics {
inline std::atomic<int> requests{0};
inline std::atomic<int> ready{0};

#ifdef QV_PROFILE_VIEWER
// GUI thread only. Observe the first completed paint of the requested
// file inside the same interval used by the original event-loop timer.
struct PagePaint {
    const QElapsedTimer &clock;
    QString file;
    double ms = -1;
    static inline PagePaint *active = nullptr;

    void expect(const QString &name)
    {
        file = name;
        ms = -1;
        active = this;
    }
    ~PagePaint() { active = nullptr; }
};
#endif

inline void recordPage(bool isReady)
{
    ++requests;
    if (isReady)
        ++ready;
}
}
