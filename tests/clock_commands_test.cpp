#include "test.h"

#include "core/clock_commands.h"

#include <chrono>
#include <string>

namespace {

using namespace std::chrono_literals;

// A registry with the clock commands on a fake clock.
struct Faked {
    Faked() {
        core::addClockCommands(registry, clock, &clock);
    }

    core::FakeClock clock;
    core::CommandRegistry registry;
};

} // namespace

TEST(wallTimesAreIsoDatesInUtcToTheMillisecond) {
    CHECK_EQUAL(core::wallText(0ms), "1970-01-01T00:00:00.000Z");
    CHECK_EQUAL(core::wallText(core::fakeClockStart), "2000-01-01T00:00:00.000Z");
    CHECK_EQUAL(core::wallText(std::chrono::milliseconds{1'709'210'096'789}), "2024-02-29T12:34:56.789Z");
    CHECK_EQUAL(core::wallText(-1ms), "1969-12-31T23:59:59.999Z");
}

TEST(clockShowsBothClocks) {
    Faked faked;
    const core::CommandReply reply = faked.registry.execute("clock");
    CHECK(reply.ok);
    CHECK_EQUAL(reply.text, "monotonic 0 us, wall 2000-01-01T00:00:00.000Z");
    CHECK(!faked.registry.execute("clock now").ok);
}

TEST(advanceMovesAFakeClockByMillisecondsToTheMicrosecond) {
    Faked faked;
    const core::CommandReply reply = faked.registry.execute("advance 1.5");
    CHECK(reply.ok);
    CHECK_EQUAL(reply.text, "monotonic 1500 us, wall 2000-01-01T00:00:00.001Z");
    faked.registry.execute("advance 16.667");
    CHECK(faked.clock.monotonicNow() == 18167us);
    faked.registry.execute("advance 0");
    CHECK(faked.clock.monotonicNow() == 18167us);
    faked.registry.execute("advance 0.0006");
    CHECK(faked.clock.monotonicNow() == 18168us);
}

TEST(advanceRefusesWhatIsNotATimeForward) {
    Faked faked;
    for (const char* line : {"advance", "advance -1", "advance x", "advance inf", "advance nan", "advance 1 2",
                             "advance 1e300", "advance 1ms"}) {
        const core::CommandReply reply = faked.registry.execute(line);
        CHECK(!reply.ok);
    }
    CHECK(faked.clock.monotonicNow() == 0us);
    CHECK_EQUAL(faked.registry.execute("advance -1").text,
                "advance takes milliseconds from 0 to 1000000000000, not \"-1\"");
}

// On the real clock time moves by itself: advance says how to get a fake one.
TEST(advanceIsRefusedOnTheRealClock) {
    core::RealClock clock;
    core::CommandRegistry registry;
    core::addClockCommands(registry, clock, nullptr);
    const core::CommandReply reply = registry.execute("advance 5");
    CHECK(!reply.ok);
    CHECK_EQUAL(reply.text, "advance moves only a fake clock: start Ocelot with --fake-clock");
    CHECK(registry.execute("clock").ok);
}
