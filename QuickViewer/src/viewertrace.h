#pragma once

// Only the dedicated profiling driver records stages. The viewer and
// regular tests compile each marker away, including its clock reads.
#ifdef QV_PROFILE_VIEWER
#include <QElapsedTimer>
#include <QJsonObject>

namespace ViewerTrace {
struct Counter;
Counter &counter(const char *name);
QJsonObject take();

class Scope
{
public:
    explicit Scope(Counter &counter);
    ~Scope();
    Q_DISABLE_COPY_MOVE(Scope)
private:
    Counter &m_counter;
    QElapsedTimer m_clock;
};
}
#define QV_TRACE(stage) \
    static auto &counter_##stage = ViewerTrace::counter(#stage); \
    const ViewerTrace::Scope scope_##stage(counter_##stage)
#else
#define QV_TRACE(stage) ((void)0)
#endif
