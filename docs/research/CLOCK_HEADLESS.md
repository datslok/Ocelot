# Clocks, headless runs and driving a hidden copy

How shipped browsers give their code a clock that tests can fake, run without a window, and let a script or an AI drive a copy nobody sees, with sources, and what Ocelot takes. Rule 10 (`CLAUDE.md`) asks for the first: the engine reads time only through its clock interface. Marked **[inf]**: a reading of the cited code, not something it states.

## Clocks

### Two clocks, not one

The wall clock "can be adjusted" and so can go backward, unfit for measuring or ordering events; the monotonic clock never decreases, so it measures ([HR-Time §2.1](https://w3c.github.io/hr-time/#dfn-monotonic-clock)). Chromium keeps them apart as two interfaces:

| Interface | Reads | Promise | Source |
|---|---|---|---|
| `base::Clock` | wall time (`Now()`) | none about order: the system clock can go back | [clock.h](https://chromium.googlesource.com/chromium/src/+/main/base/time/clock.h) |
| `base::TickClock` | monotonic ticks (`NowTicks()`) | "never decrease", may "stand still" | [tick_clock.h](https://chromium.googlesource.com/chromium/src/+/main/base/time/tick_clock.h) |

Code takes the clock it needs (`SetTickClockForTesting()`); `DefaultTickClock` is the real one; `SimpleTestTickClock` is the fake: `Advance(delta)` (never negative) and `SetNowTicks()`, lock-protected ([simple_test_tick_clock.h](https://chromium.googlesource.com/chromium/src/+/main/base/test/simple_test_tick_clock.h)).

### Time that moves only when a test says

- **Chromium's `TaskEnvironment` with `MOCK_TIME`:** delayed tasks run on a mock clock that "only advances when reaching idle", and `Time::Now`, `TimeTicks::Now` follow it. `FastForwardBy(d)` advances and runs every task due within d, in order; `AdvanceClock(d)` moves time alone; `FastForwardUntilNoTasksRemain` spins forever with a repeating timer ([task_environment.h](https://chromium.googlesource.com/chromium/src/+/main/base/test/task_environment.h)).
- **Headless Chrome's virtual time** (`Emulation.setVirtualTimePolicy`, [protocol](https://raw.githubusercontent.com/ChromeDevTools/devtools-protocol/master/pdl/domains/Emulation.pdl)): a synthetic time source for every frame. `advance`: when the scheduler runs out of immediate work, time jumps to the next delayed task; `pause`: time stands still; `pauseIfNetworkFetchesPending`: still while a fetch is pending. A `budget` of virtual milliseconds, then an event; `initialVirtualTime` sets what `Now` first returns. `--virtual-time-budget` on the command line "acts as a fast-forward for any time-dependent code" ([headless CLI](https://developer.chrome.com/docs/automation-and-testing/headless-cli.md.txt)). Its expiry was made deterministic in 2017 with a highest-priority control queue ([CL 2841463003](https://codereview.chromium.org/2841463003)).
- **Firefox:** `nsIDOMWindowUtils.advanceTimeAndRefresh(ms)` takes over the refresh driver's timing: it stops refreshing on its own, advances by the argument and refreshes once ([nsIDOMWindowUtils.idl](https://searchfox.org/mozilla-central/source/dom/interfaces/base/nsIDOMWindowUtils.idl)); reftests snapshot right after `load`, or once the page removes `reftest-wait` ([reftest docs](https://firefox-source-docs.mozilla.org/layout/Reftest.html)).
- **Ladybird and Servo:** no fake or virtual clock found (a code search; absence not confirmed). Ladybird's test runner waits for the page with a per-test timeout of 30 s instead ([test-web](https://github.com/LadybirdBrowser/ladybird/blob/master/Tests/LibWeb/test-web/Application.cpp)).

### What pages see (later, phase 7)

HR-Time coarsens what pages read: 100 µs or coarser by default, 5 µs or coarser when cross-origin isolated, jitter allowed, because precise timers enable cache attacks, fingerprinting and Spectre-style side channels ([coarsen time](https://w3c.github.io/hr-time/#dfn-coarsen-time), [§11.1](https://w3c.github.io/hr-time/#clock-resolution)). Chrome: 100 µs, 5 µs isolated, since Chrome 91 ([Chrome blog](https://developer.chrome.com/blog/cross-origin-isolated-hr-timers)). Firefox: `performance.now()` to 20 µs in January 2018 ([Mozilla](https://blog.mozilla.org/security/2018/01/03/mitigations-landing-new-class-timing-attack/)); `Date.now` at 1 ms ([MDN](https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/Date/now)). The coarsening sits between the clock and the page, so the clock interface itself stays exact.

### What Ocelot takes

- **Two clocks in one interface** (`core::Clock`): `monotonicNow()` in microseconds since an arbitrary start, never decreasing; `wallNow()` in milliseconds since 1970, which may jump. Real: `std::chrono::steady_clock` and `system_clock`, standard C++, so `core/` holds it with no OS header.
- **A fake clock** (`FakeClock`), Chromium's `SimpleTestTickClock`: stands still until advanced, never backward; its wall time starts at a fixed date, so the same test gives the same `Date.now()`.
- **Time moves when the browser is idle, later:** the main loop will wait through the clock (`waitUntil`), so a real clock sleeps and a fake one jumps to the next timer, Chrome's `advance` policy. It arrives with the first timers (phase 7), as nothing waits on time before.
- **Coarsening for pages** with `performance.now()` and `Date.now()` (phase 7), as HR-Time says, outside the clock.
- **Cost:** reading a clock is one call; the fake clock is a number. Nothing runs while idle.

## Headless and hidden copies

| Browser | Without a window | Where pixels come from |
|---|---|---|
| Chrome | New headless (Chrome 112) is the same code as headed: it "creates, but doesn't display, any platform windows"; on Windows a real HWND kept hidden, cloaked through DWM, 800 by 600 ([headless](https://developer.chrome.com/docs/chromium/headless), [hwnd_message_handler_headless.cc](https://chromium.googlesource.com/chromium/src/+/HEAD/ui/views/win/hwnd_message_handler_headless.cc)). `--dump-dom`, `--screenshot`, `--window-size`, `--print-to-pdf` | The compositor's frame, not the OS window [inf] |
| Firefox | `--headless` (Windows, Linux, macOS); `--screenshot [path]` implies it; `--window-size` ([command line](https://searchfox.org/firefox-main/source/browser/docs/CommandLineParameters.md)) | The harness's snapshot of the window's contents |
| Ladybird | `--headless[=screenshot\|layout-tree\|text\|manual\|terminal]`, 800 by 600 ([Application.cpp](https://github.com/LadybirdBrowser/ladybird/blob/master/Libraries/LibWebView/Application.cpp)). Its test runner compares layout-tree dumps and text with expected files, ref tests by screenshots with fuzzy matching, writing `.actual`, `.expected` and `.diff` PNGs on failure ([Testing.md](https://github.com/LadybirdBrowser/ladybird/blob/master/Documentation/Testing.md)) | Its own rasterizer's bitmap, asked for through an API |
| Servo | `-z, --headless`; `-o out.png` "after waiting for a stable image"; `-x` exits once loaded and stable ([prefs.rs](https://github.com/servo/servo/blob/main/ports/servoshell/prefs.rs)) | Its own rendering |

**Each headless mode is a view of something the engine already makes:** Ladybird's layout-tree and text modes print what its layout and DOM hold; screenshots read the engine's own bitmap. None captures the OS window.

### What Ocelot takes

- **`--headless --dump` arrives with what it dumps:** `dom` with the tree builder (phase 2), `layout` and `png` with layout and the CPU rasterizer (phase 3), Ladybird's way; before them there is nothing to dump.
- **Screenshots come from the CPU pixel buffer,** never the OS window, so a hidden or covered window and a headless run give the same pixels. They arrive with that buffer (the window step).
- **A hidden copy for Claude now:** `--pipe claude`, driven by commands, quit and checked in the same step (the `drive-browser` skill); `--hidden` (a window never shown, as Chrome's cloaked HWND) and `screenshot` join when the window exists.
- **Viewport by default 800 by 600** for headless and reference pages, as Chrome and Ladybird.

## Screenshots

| Who | Gives | Source |
|---|---|---|
| WebDriver, "Take Screenshot" | The page as a PNG, base64-encoded in the reply | [WebDriver §17.1](https://w3c.github.io/webdriver/#take-screenshot) |
| Chrome's DevTools protocol | `Page.captureScreenshot`: PNG by default, JPEG or WebP on request | [Page domain](https://chromedevtools.github.io/devtools-protocol/tot/Page/#method-captureScreenshot) |
| Chrome headless | `--screenshot` writes `screenshot.png` | [headless](https://developer.chrome.com/docs/chromium/headless) |
| Firefox, Ladybird | `--screenshot [path]`; Ladybird's `--headless=screenshot` (above) | (above) |

**PNG without compression:** a PNG holds its rows, each led by a filter byte, in a zlib stream ([PNG §10](https://www.w3.org/TR/png-3/#10Compression)); deflate allows stored blocks, a header byte, `LEN` and its one's complement `NLEN`, then up to 65535 bytes as they are ([RFC 1951 §3.2.4](https://www.rfc-editor.org/rfc/rfc1951#section-3.2.4)); zlib adds a 2-byte header and an Adler-32 of the data ([RFC 1950](https://www.rfc-editor.org/rfc/rfc1950)). Each chunk ends with a CRC-32 of its type and data ([PNG §5.3](https://www.w3.org/TR/png-3/#5Chunk-layout)).

### What Ocelot takes

- **`screenshot <file>`** writes the pixel buffer as a PNG: 8-bit RGB, filter 0 on every row, stored blocks (the user's pick: exact and small to write; real compression replaces them with phase 4's compression work). 2.4 MB at 1024 by 768.
- **From the buffer, never the screen,** so a hidden or covered window gives the same file.
