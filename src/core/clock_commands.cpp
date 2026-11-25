#include "core/clock_commands.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <optional>
#include <system_error>

namespace core {

namespace {

using std::chrono::microseconds;
using std::chrono::milliseconds;

// The longest step advance takes: about 31 years, far past any test, and far inside the microsecond count's range.
constexpr double longestAdvanceMilliseconds = 1e12;

std::string clockText(const Clock& clock) {
    return "monotonic " + std::to_string(clock.monotonicNow().count()) + " us, wall " + wallText(clock.wallNow());
}

// Milliseconds as typed (16.667), rounded to the microsecond; nothing for text that is not wholly a number in range.
std::optional<microseconds> readStep(const std::string& text) {
    double value = 0;
    const char* end = text.data() + text.size();
    const std::from_chars_result result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value) || value < 0 ||
        value > longestAdvanceMilliseconds) {
        return std::nullopt;
    }
    return microseconds{std::llround(value * 1000)};
}

CommandReply advanceCommand(const Clock& clock, FakeClock* fake, const CommandArguments& arguments) {
    if (fake == nullptr) {
        return commandError("advance moves only a fake clock: start Ocelot with --fake-clock");
    }
    if (arguments.size() != 1) {
        return commandError("Usage: advance <milliseconds>");
    }
    const std::optional<microseconds> step = readStep(arguments.front());
    if (!step) {
        char limit[32];
        std::snprintf(limit, sizeof(limit), "%.0f", longestAdvanceMilliseconds);
        return commandError(std::string("advance takes milliseconds from 0 to ") + limit + ", not \"" +
                            arguments.front() + "\"");
    }
    fake->advance(*step);
    return commandOk(clockText(clock));
}

} // namespace

/*
 * Days and the time of day from the standard calendar (C++20 chrono), floored, so a time before 1970 still reads
 * forward: one millisecond before is 1969-12-31T23:59:59.999Z.
 */
std::string wallText(milliseconds sinceEpoch) {
    const std::chrono::sys_time<milliseconds> time{sinceEpoch};
    const std::chrono::sys_days day = std::chrono::floor<std::chrono::days>(time);
    const std::chrono::year_month_day date{day};
    const std::chrono::hh_mm_ss<milliseconds> clock{time - day};
    char text[40];
    std::snprintf(text, sizeof(text), "%04d-%02u-%02uT%02d:%02d:%02d.%03dZ", static_cast<int>(date.year()),
                  static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()),
                  static_cast<int>(clock.hours().count()), static_cast<int>(clock.minutes().count()),
                  static_cast<int>(clock.seconds().count()), static_cast<int>(clock.subseconds().count()));
    return text;
}

void addClockCommands(CommandRegistry& registry, const Clock& clock, FakeClock* fake) {
    registry.add("clock", "clock", "Shows the monotonic clock and the wall clock.",
                 [&clock](const CommandArguments& arguments) {
                     if (!arguments.empty()) {
                         return commandError("clock takes nothing");
                     }
                     return commandOk(clockText(clock));
                 });
    registry.add("advance", "advance <milliseconds>",
                 "Moves a fake clock forward (--fake-clock), e.g. advance 16.667 for one frame at 60 Hz.",
                 [&clock, fake](const CommandArguments& arguments) { return advanceCommand(clock, fake, arguments); });
}

} // namespace core
