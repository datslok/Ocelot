#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace core {

/*
 * The browser's time (CLAUDE.md rule 10): the engine reads time only through a Clock it is handed, never the OS's, so
 * a test hands it a fake one and the same page gives the same results. Two clocks, as Chromium's Clock and TickClock
 * and HR-Time keep them apart (docs/research/CLOCK_HEADLESS.md):
 * - monotonic: for measuring and ordering; never goes back, may stand still;
 * - wall: the date and time, for Date.now() and cookies; may jump when the system's time is set.
 * What pages see is coarsened later, outside the clock (phase 7), so the clock itself stays exact.
 */
class Clock {
public:
    virtual ~Clock() = default;

    // Microseconds since an arbitrary start (the clock's making), never less than before.
    virtual std::chrono::microseconds monotonicNow() const = 0;

    // Milliseconds since 1970-01-01 00:00 UTC.
    virtual std::chrono::milliseconds wallNow() const = 0;
};

// The system's clocks, through the standard library, so core/ holds it without an OS header.
class RealClock final : public Clock {
public:
    RealClock();

    std::chrono::microseconds monotonicNow() const override;
    std::chrono::milliseconds wallNow() const override;

private:
    std::chrono::steady_clock::time_point start;
};

// Where a fake clock's date starts: 2000-01-01 00:00 UTC, so a test's Date.now() is the same every run.
inline constexpr std::chrono::milliseconds fakeClockStart{946'684'800'000};

/*
 * A clock that stands still until advanced, Chromium's SimpleTestTickClock: both clocks move together, the wall clock
 * in whole milliseconds of the time advanced. Safe to read from any thread while one thread advances it.
 */
class FakeClock final : public Clock {
public:
    explicit FakeClock(std::chrono::milliseconds startDate = fakeClockStart);

    std::chrono::microseconds monotonicNow() const override;
    std::chrono::milliseconds wallNow() const override;

    // Moves time forward. Throws std::invalid_argument for a negative step: a monotonic clock never goes back.
    void advance(std::chrono::microseconds by);

private:
    std::chrono::milliseconds startDate;
    std::atomic<std::int64_t> elapsedMicroseconds{0};
};

} // namespace core
