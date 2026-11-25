#include "test.h"

#include "core/clock.h"

#include <chrono>
#include <cstdint>
#include <stdexcept>

namespace {

using std::chrono::microseconds;
using std::chrono::milliseconds;
using namespace std::chrono_literals;

bool advanceThrows(core::FakeClock& clock, microseconds by) {
    try {
        clock.advance(by);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

} // namespace

TEST(theRealMonotonicClockStartsNearZeroAndNeverGoesBack) {
    const core::RealClock clock;
    microseconds previous = clock.monotonicNow();
    CHECK(previous >= 0us);
    CHECK(previous < 1s);
    for (int read = 0; read < 10000; ++read) {
        const microseconds now = clock.monotonicNow();
        CHECK(now >= previous);
        previous = now;
    }
}

// The real wall clock is the system's: within a second of what the standard library says now.
TEST(theRealWallClockIsTheSystemsTime) {
    const core::RealClock clock;
    const auto system = std::chrono::duration_cast<milliseconds>(std::chrono::system_clock::now().time_since_epoch());
    const milliseconds wall = clock.wallNow();
    CHECK(wall - system < 1s);
    CHECK(system - wall < 1s);
}

TEST(aFakeClockStartsAtZeroOnAFixedDateAndStandsStill) {
    const core::FakeClock clock;
    CHECK(clock.monotonicNow() == 0us);
    CHECK(clock.wallNow() == core::fakeClockStart);
    CHECK_EQUAL(core::fakeClockStart.count(), std::int64_t{946684800000});
    CHECK(clock.monotonicNow() == 0us);
}

TEST(advancingMovesBothClocksTogether) {
    core::FakeClock clock;
    clock.advance(2500us);
    CHECK(clock.monotonicNow() == 2500us);
    CHECK(clock.wallNow() == core::fakeClockStart + 2ms);
    clock.advance(500us);
    CHECK(clock.monotonicNow() == 3000us);
    CHECK(clock.wallNow() == core::fakeClockStart + 3ms);
}

TEST(aFakeClockNeverGoesBack) {
    core::FakeClock clock;
    clock.advance(10us);
    CHECK(advanceThrows(clock, -1us));
    CHECK(clock.monotonicNow() == 10us);
    CHECK(!advanceThrows(clock, 0us));
}

TEST(aFakeClockMayStartOnAnotherDate) {
    const core::FakeClock clock(milliseconds{1'700'000'000'000});
    CHECK(clock.wallNow() == milliseconds{1'700'000'000'000});
}

// Code is handed a clock and cannot tell which: the same reads give the fake's numbers.
TEST(codeReadsWhicheverClockItIsGiven) {
    core::FakeClock fake;
    fake.advance(7ms);
    const core::Clock& clock = fake;
    CHECK(clock.monotonicNow() == 7000us);
    CHECK(clock.wallNow() == core::fakeClockStart + 7ms);
}
