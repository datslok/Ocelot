#pragma once

#include "core/clock.h"
#include "core/command_registry.h"

#include <chrono>
#include <string>

namespace core {

/*
 * The commands that show and move the browser's time (docs/architecture/clock.md):
 *   clock          both clocks: "monotonic 1500 us, wall 2000-01-01T00:00:00.001Z"
 *   advance <ms>   moves a fake clock forward, in milliseconds, fractions to the microsecond (advance 16.667)
 * fake is the clock again when it is a FakeClock (--fake-clock), else null: advance is refused on the real clock. Both
 * must outlive the registry.
 */
void addClockCommands(CommandRegistry& registry, const Clock& clock, FakeClock* fake);

// A wall time as ISO 8601 in UTC to the millisecond: 2000-01-01T00:00:00.000Z.
std::string wallText(std::chrono::milliseconds sinceEpoch);

} // namespace core
