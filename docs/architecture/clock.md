# The clock

Covers: `src/core/clock`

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

## Checked

The docs check fails on the OS's clock read in `src/` outside `core/clock.h`, `core/clock.cpp` and `platform/` (`docs/architecture/docs-check.md`): the standard library's clocks, C's `time()` and `clock()`, Windows' and POSIX's own. `platform/` may, as its waits (the pipe's timeouts) are the OS's business, not the engine's behaviour.

## Tests

`tests/clock_test.cpp`: the real monotonic clock near 0 and never back over 10,000 reads, the real wall clock within a second of the system's; the fake one still, on its fixed date, both clocks moving together (whole milliseconds), never back, another start date, read through the interface.
