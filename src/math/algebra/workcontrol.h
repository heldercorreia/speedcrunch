// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_WORKCONTROL_H
#define MATH_ALGEBRA_WORKCONTROL_H

#include <atomic>
#include <chrono>
#include <cstdint>

namespace Algebra {

// Why long work stopped early.
enum class StopReason { None, Cancelled, TimeLimit, SizeLimit };

// Thrown by WorkControl::check() and by code that hits a size limit.
struct WorkStopped {
    StopReason reason;
};

// Lets long algebra work stop at a deadline or when another thread asks.
// Only reads an atomic flag and the clock, so the work can run on a worker
// thread. One control belongs to one computation.
class WorkControl {
public:
    using Clock = std::chrono::steady_clock;

    WorkControl() = default;
    explicit WorkControl(Clock::time_point deadline) : m_deadline(deadline), m_hasDeadline(true) {}

    void setDeadline(Clock::time_point deadline)
    {
        m_deadline = deadline;
        m_hasDeadline = true;
    }
    void setCancelFlag(const std::atomic<bool>* flag) { m_cancel = flag; }

    bool hasDeadline() const { return m_hasDeadline; }
    Clock::time_point deadline() const { return m_deadline; }

    // Cheap to call often: the clock is read every few calls.
    void check()
    {
        if (++m_calls % 8 != 0)
            return;
        const StopReason reason = stopReason();
        if (reason != StopReason::None)
            throw WorkStopped{reason};
    }

    // For loops whose steps are slow: reads the clock on every call.
    void checkNow()
    {
        const StopReason reason = stopReason();
        if (reason != StopReason::None)
            throw WorkStopped{reason};
    }

    StopReason stopReason() const
    {
        if (m_cancel && m_cancel->load(std::memory_order_relaxed))
            return StopReason::Cancelled;
        if (m_hasDeadline && Clock::now() >= m_deadline)
            return StopReason::TimeLimit;
        return StopReason::None;
    }

    // A sub-budget ends at whichever comes first.
    WorkControl withTimeLimit(std::chrono::milliseconds limit) const
    {
        WorkControl sub(*this);
        const Clock::time_point end = Clock::now() + limit;
        if (!sub.m_hasDeadline || end < sub.m_deadline)
            sub.setDeadline(end);
        sub.m_calls = 0;
        return sub;
    }

private:
    const std::atomic<bool>* m_cancel = nullptr;
    Clock::time_point m_deadline;
    bool m_hasDeadline = false;
    std::uint32_t m_calls = 0;
};

} // namespace Algebra

#endif // MATH_ALGEBRA_WORKCONTROL_H
