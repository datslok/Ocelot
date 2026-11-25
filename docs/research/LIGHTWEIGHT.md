# Lightweight: little RAM and CPU

The user games with the browser open, so Ocelot must leave memory and CPU to the game: little RAM, and close to no CPU when nothing on screen changes. This file gathers how shipped browsers keep both down, with sources and numbers, and what Ocelot takes from them. Vendor numbers are the vendors' own measurements; each is marked with its year.

## Where a browser's memory goes

| Cost | What shipped browsers found | Source |
|---|---|---|
| Each process | Firefox content process base overhead 17-21 MB on Windows 10, 25-35 MB on Linux and macOS (2018), with a goal below 10 MB; Fission gives each site its own process, estimated at 100 or more in an average session | [Fission memory](https://wiki.mozilla.org/Project_Fission/Memory), [Firefox process model](https://firefox-source-docs.mozilla.org/dom/ipc/process_model.html) |
| A process per site | Chrome's Site Isolation: about 10-13% more memory on desktop with many tabs (Chrome 67, 2018); 3-5% on Android isolating only logged-in sites (Chrome 77) | [Chromium: Site Isolation](https://chromium.org/Home/chromium-security/site-isolation) |
| The JavaScript heap | V8's pointer compression (32-bit offsets instead of 64-bit pointers) cut the heap by about 35-40% on real sites (V8 8.0, 2019); tagged values are about 70% of V8's heap | [V8: pointer compression](https://v8.dev/blog/pointer-compression), [InfoQ on V8 8.0](https://www.infoq.com/news/2019/12/v8-8-0-heap-reduction) |
| Strings | WebKit estimated 3-5% of total memory saved by 8-bit strings where text fits (2011); Blink's strings are Latin-1 (1 byte a character) or UTF-16 | [WebKit bug 66161](https://bugs.webkit.org/show_bug.cgi?id=66161), [Chromium latin1_string_conversions.h](https://sources.debian.org/src/chromium/140.0.7339.80-1/base/strings/latin1_string_conversions.h) |
| Decoded images | A decoded picture costs 4 bytes a pixel whatever its file size: a 1920 x 1080 image is about 8 MB | Arithmetic |
| Tabs not looked at | Edge's sleeping tabs: about 32% less memory overall at launch (2020); later 83-85% of a sleeping tab's own memory, 16% of the whole browser's (2022) | [Edge blog 2020](https://blogs.windows.com/msedgedev/2020/12/09/sleeping-tabs-beta-performance/), [Edge blog 2022](https://blogs.windows.com/msedgedev/2022/04/07/sleeping-tabs-edge-100-improvements/), [Edge 105](https://blogs.windows.com/msedgedev/2022/12/06/sleeping-tabs-edge-105-sleep-before-discarding/) |

## Where a browser's CPU goes

- **Timers in hidden tabs.** Chrome runs each hidden tab's timers at most once a second, in batches (Chrome 57); since Chrome 87-88, a page hidden over 5 minutes, silent for 30 s, with chained timers, has them checked once a minute ("intensive throttling"), up to 5 times less CPU in Google's tests. Audible pages and WebRTC are exempt. Safari has a similar rule after about 2.5 minutes (Safari 13.1.1, reported in Chromium's intent). [Chrome 88 timers](https://developer.chrome.com/blog/timer-throttling-in-chrome-88), [Chromium blog 2020](https://blog.chromium.org/2020/11/tab-throttling-and-more-performance.html), [Background tabs in Chrome 57](https://developer.chrome.com/blog/background_tabs), [Intent to ship](https://groups.google.com/a/chromium.org/g/blink-dev/c/8En_5DqV_fU/m/P23eNeUWAgAJ)
- **Lining timers up.** WebKit aligns background timers to regular intervals so the CPU wakes fewer times. [WebKit bug 98474](https://bugs.webkit.org/show_bug.cgi?id=98474), [WebKit: web content and power](https://webkit.org/blog/8970/how-web-content-can-affect-power-usage/)
- **Painting.** The HTML spec's event loop only "updates the rendering" (animation frames, style, layout, paint) for documents that are shown and have a reason to; a hidden tab gets no `requestAnimationFrame` callbacks. A page that does not change needs no painting at all.
- **Sleeping tabs** in Edge used about 37% less CPU than awake ones at launch (2020), 26% in a later summary.

## Features for gamers

- **Edge, "PC gaming boost"** (was "efficiency mode for PC gaming"): detects that a game is running and cuts Edge's CPU use until it stops; needs sleeping tabs on. Microsoft warns pages may feel slower meanwhile. [Edge: PC gaming performance](https://www.microsoft.com/en-us/edge/features/pc-gaming-performance), [Edge performance features](https://support.microsoft.com/en-us/edge/learn-about-performance-features-in-microsoft-edge), [Windows blog 2022](https://blogs.windows.com/windowsexperience/2022/06/23/welcome-to-the-best-browser-for-gamers/)
- **Opera GX, "GX Control"**: a RAM limiter (a cap the user sets, and a "hard limit" switch so it never goes above) and a CPU limiter in steps of 25%; off by default. Guides suggest 2-4 GB and 25-50% while gaming. [Opera: GX Control](https://www.opera.com/gx/features/gx-control), [PC Gamer](https://www.pcgamer.com/operas-new-gaming-browser-lets-you-set-limits-on-cpu-and-ram-usage), [PCWorld](https://www.pcworld.com/article/2850204/i-love-this-opera-gx-feature-that-protects-your-gaming-fps.html)

## What Windows offers

- **EcoQoS** (Windows 11): a process tags itself as low-importance with `SetProcessInformation` (`ProcessPowerThrottling`, execution speed), and Windows runs it on efficient cores at low clocks. Task Manager's "Efficiency mode" is EcoQoS plus low base priority. Firefox has a bug proposing EcoQoS for background content processes; whether browsers ship it was not confirmed. [Introducing EcoQoS](https://devblogs.microsoft.com/performance-diagnostics/introducing-ecoqos/), [Efficiency mode](https://devblogs.microsoft.com/performance-diagnostics/reduce-process-interference-with-task-manager-efficiency-mode/), [SetProcessInformation](https://learn.microsoft.com/windows/win32/api/processthreadsapi/nf-processthreadsapi-setprocessinformation), [Firefox bug 1796525](https://bugzilla.mozilla.org/show_bug.cgi?id=1796525)
- **Detecting a game**: not yet researched, and maybe never needed (point 5 below). Candidates: Windows' notification state for a full-screen Direct3D app, a foreground window covering the screen. Guesswork either way: borderless windowed games, launchers, and full-screen video that is not a game.

## Process models

| Browser | Model |
|---|---|
| Chromium | A browser process, a GPU process, a network process, a renderer process per site (Site Isolation) |
| Firefox (Fission) | A parent process, a content process per site, 3 content processes started ahead of need |
| Ladybird | A browser process, a WebContent process per tab, a RequestServer for the network, ImageDecoder processes for images ([Ladybird README](https://github.com/LadybirdBrowser/ladybird)) |

Each process costs its base overhead (above) on top of its pages. More processes buy safety and crash isolation; fewer buy memory.

## What this means for Ocelot

1. **Idle is free.** With nothing changing on screen, Ocelot does no work: the window waits for events rather than drawing frames in a loop, and painting happens only for damaged pixels (CLAUDE.md rule 15). Hidden tabs and a minimised window paint nothing.
2. **Background tabs cost almost nothing**, in stages, as Chrome and Edge do: timers at most once a second when hidden, once a minute after 5 minutes; then asleep (scripts frozen, decoded images and caches dropped, the page kept); then discarded after long idle or when memory is short (reloaded when shown).
3. **Few processes, measured.** Rule 9 keeps page code behind message-shaped interfaces, so the number of processes is a choice, not a given. Start with as few as safety allows, measure each process's base overhead, cap the count, and put background work under EcoQoS.
4. **Lean data.** Strings as Latin-1 or UTF-16 like Blink (phase 2); compact DOM nodes; pointer compression in the JS heap (32-bit offsets in one reserved block) from the start of the JS engine; decoded images kept only near the visible area; every cache with a size budget in its settings.
5. **Gaming, in two steps.**
   - **First, no detection at all:** while gaming, Ocelot's window is minimised or behind the game, so every tab counts as hidden and is throttled by point 2. This covers most gaming for free.
   - **Then a game-mode switch** (a button or hotkey) for what that misses: a tab visible on a second monitor is throttled too, Ocelot's processes go under EcoQoS, and an optional RAM cap applies like Opera GX's. Pages playing sound or video are exempt, as in Chrome's throttling, so music, a guide or a stream keep playing.
   - **Detecting a game** to flip the switch automatically, as Edge does, comes only if the switch turns out to be forgotten in practice: detection is guesswork on Windows and needs research of its own.
6. **Measured, not hoped.** A benchmark records RAM and idle CPU for a set of pages, and each plan states what its feature costs in memory and CPU, idle and in the background included.
