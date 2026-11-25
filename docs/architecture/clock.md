# The clock

Covers: `src/core/clock`, `src/core/clock_commands`

The browser's time (CLAUDE.md rule 10): the engine reads it only through a `core::Clock` it is handed, never the OS's, so a test hands it a fake one and the same page gives the same results. Why it is shaped this way, and what Chromium, Firefox, Ladybird and Servo do: `docs/research/CLOCK_HEADLESS.md`.

## Two clocks in one interface

| Read | Gives | Promise |
|---|---|---|
| `monotonicNow()` | `std::chrono::microseconds` since the clock was made | never less than before; may stand still. For measuring and ordering |
| `wallNow()` | `std::chrono::milliseconds` since 1970-01-01 00:00 UTC | may jump when the system's time is set. For `Date.now()`, cookies, file times |

Kept apart as Chromium's `Clock` and `TickClock` and HR-Time keep them: the wall clock can go back, so it never measures. What pages read is coarsened later (phase 7), between the clock and the page, so the clock stays exact.

## The real and the fake clock

- **`RealClock`:** `std::chrono::steady_clock`, counted from the clock's making so it starts near 0, and `system_clock`. Standard C++, so `core/` holds it with no OS header.
- **`FakeClock`:** Chromium's `SimpleTestTickClock`. It stands still until `advance(by)` moves both clocks together, the wall clock in whole milliseconds of the time advanced; a negative step is `std::invalid_argument`. Its date starts at `fakeClockStart`, 2000-01-01 00:00 UTC, or a date given, so a test's `Date.now()` is the same every run. Read from any thread while one thread advances it (an atomic count).
- **Cost:** a read is one call; the fake is a number. Nothing runs while idle.

## Commands and `--fake-clock`

`addClockCommands(registry, clock, fake)` (`core/clock_commands`), `fake` the same clock when it is a `FakeClock`, else null:

| Command | Does |
|---|---|
| `clock` | both clocks: `monotonic 1016667 us, wall 2000-01-01T00:00:01.016Z` |
| `advance <ms>` | moves a fake clock forward, in milliseconds as typed (`advance 16.667`, one frame at 60 Hz), rounded to the microsecond; 0 to 10^12 ms (about 31 years), finite. On the real clock: refused, saying to start with `--fake-clock` |

- `wallText` writes a wall time as ISO 8601 in UTC to the millisecond, through C++20's calendar, floored so a time before 1970 still reads forward (one millisecond before is `1969-12-31T23:59:59.999Z`).
- **`--fake-clock`** (`app/launch_options`) starts a copy on a `FakeClock`; `main` hands the commands the clock chosen. A launch option, never a setting, so a saved file can never fake someone's clock.

## Checked

The docs check fails on the OS's clock read in `src/` outside `core/clock.h`, `core/clock.cpp` and `platform/` (`docs/architecture/docs-check.md`): the standard library's clocks, C's `time()` and `clock()`, Windows' and POSIX's own. `platform/` may, as its waits (the pipe's timeouts) are the OS's business, not the engine's behaviour.

## Tests

`tests/clock_test.cpp`: the real monotonic clock near 0 and never back over 10,000 reads, the real wall clock within a second of the system's; the fake one still, on its fixed date, both clocks moving together (whole milliseconds), never back, another start date, read through the interface.

`tests/clock_commands_test.cpp`: dates as text (1970, 2000, a leap day, before 1970), `clock`, `advance` in fractions (rounded: 0.0006 ms is 1 µs), its refusals (none, negative, not a number, infinite, too large, a unit) and on the real clock. `tests/launch_options_test.cpp` has `--fake-clock`.
