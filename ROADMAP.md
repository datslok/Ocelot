# Roadmap

Ocelot: a web browser written from scratch in C++23: its own HTML, CSS, layout, painting, networking and JavaScript engine. Fast and capable, with a built-in ad blocker and plugins written in JavaScript.

Each phase ends with a **milestone**: something you can run and see. A phase is done when its milestone works and has tests.

Each step is one short line: what it builds, its branch names and the doc holding its plan. Research and the reasons for this order: [docs/research/BROWSER_PLAN.md](docs/research/BROWSER_PLAN.md).

**Principles**
- Usable early: simple sites, with the ad blocker, before the JS engine exists. Then outward to heavier sites.
- Specs to the letter, checked by their conformance suites (html5lib-tests, test262, WPT).
- Every page is untrusted: the engine reaches the outside only through message-shaped interfaces, so it can move into a sandboxed process.
- Cost grows with what changed or is seen, never with the page or filter list size.
- Measure before optimising.
- Light: little RAM, no CPU when idle, hidden tabs nearly free, so games run beside it ([plan](docs/research/LIGHTWEIGHT.md)).

**Order of work:** as the phases sit in this file.

**Status:** phase 0 done; **phase 1, text, is current.**

---

## Phase 0: Foundations (done)

Milestone: a window, driven from the command line.

- [x] Repo (private), `.gitattributes` (LF), CMake + Ninja presets (debug, release), `.clang-format` (1TBS): `repo-setup`
- [x] Our own test framework: tests register themselves, `CHECK` and `REQUIRE` print both values: `repo-setup`
- [x] The visible test runner (`tools/visible_tests.ps1`, a progress bar): `repo-setup`
  - [x] 1. The script: tests in a window of their own, the log printed after
  - [x] 2. The bar's logic: last run's times per test, the share done, the time left
  - [x] 3. The bar on the window, scrolling; `--times`; on failure the window stays open (closed, or 60 s)
- [x] `tools/docs_check.py`: layers, budgets, prose length, roadmap lines, paths, index, `Covers:`, repeated text, `--report`: `docs-check`
  - [x] 1. The skeleton; budgets, long lines in rule files, roadmap step length
  - [x] 2. Paths named in docs exist, every doc in the index, every folder on a `Covers:` line
  - [x] 3. Layers: each `#include` in `src/` from a lower layer only
  - [x] 4. No 12 words repeated between docs
  - [x] 5. `--report`: warnings for the docs review, never a failure
  - [x] 6. Run by `visible_tests.ps1`; the first real run and fixing what it finds
- [x] Claude Code hooks, so the hard rules a script can check are checked: `claude-hooks`
  - [x] 1. `tools/hooks/claude_hooks.py` and its tests, run by the suite; `.claude/settings.json`
  - [x] 2. Forbidden flags in commands and build files, commits on `main`, merges without `--no-ff`, slow runs ask first
  - [x] 3. Before a commit: facts gone from every doc, and changed code whose architecture doc did not change
  - [x] 4. When a turn ends: Claude's own browser copies still running
  - [x] 5. Each edited C++ file formatted with `.clang-format`
- [x] Source checks: OS headers only in `platform/`, formatting, no personal details in a commit: `source-checks`
  - [x] 1. OS headers (Windows, POSIX, SDL) only in `platform/`, in `docs_check.py`'s include scan
  - [x] 2. `tools/format_check.py`: every C++ file of ours matches `.clang-format`, run by `visible_tests.ps1`
  - [x] 3. Git hooks refuse personal details (home folders, emails, a private list outside the repo): `tools/githooks/`
- [x] Settings with `visit()`, `settings.cfg`, commands, `--send` over a named pipe: `settings-commands`, [plan](docs/research/SETTINGS_COMMANDS.md)
  - [x] 1. The settings visitor: each field named once, typed, with limits and start-up-only fields
  - [x] 2. `settings.cfg`: changed values only, unknown keys kept, saved atomically; `--set` on top
  - [x] 3. The command registry and the settings commands (`help`, `set`, `get`, `list`, `reset`, `save-settings`)
  - [x] 4. The pipe in `platform/`: current user only, a thread asleep until a line; `--send`, `--pipe`
  - [x] 5. The Stop hook and docs look for `--pipe claude` instead of `--port 47620`
- [x] The clock (real and fake) and its commands, the `drive-browser` skill: `clock-and-driving`, [plan](docs/research/CLOCK_HEADLESS.md)
  - [x] 1. `core::Clock`: a monotonic and a wall clock, real and fake (still until advanced, a fixed start date)
  - [x] 2. The `clock` and `advance` commands; `--fake-clock`
  - [x] 3. The `drive-browser` skill: a hidden copy on `--pipe claude`, driven, quit and checked in one step
- [x] SDL3 window and input; a CPU pixel buffer presented only when it changed, no CPU when idle: `window`, [plan](docs/research/WINDOW.md)
  - [x] 1. SDL 3.4.20 fetched by `tools/fetch_sdl.py` (SHA-256 checked), static, unused subsystems off
  - [x] 2. `base/`: rects and a pixel buffer (one 32-bit format, fills, damaged rects merged)
  - [x] 3. `platform::Window`: video only, timer resolution left alone, waking from the pipe's thread; close quits
  - [x] 4. `--hidden`, a window never shown, so the `drive-browser` skill's copies stay out of sight
  - [x] 5. Damaged rects copied to the window surface; resize and live drag repaint; the display scale kept
  - [x] 6. Input as our own events: keys (HID usages), text, mouse, wheel; a setting printing them
  - [x] 7. `appearance.colorScheme` (dark by default, the spec's way) replaces `window.background`
  - [x] 8. Idle measured: RAM and wakes per second of an open window, in the build log
- [x] `screenshot` from the pixel buffer, never the OS window: `screenshot`, [plan](docs/research/CLOCK_HEADLESS.md)
  - [x] 1. CRC-32 in `base/`; zlib with stored (uncompressed) blocks and Adler-32 in `compression/`
  - [x] 2. A PNG writer in `image/`: 8-bit RGB, one IDAT
  - [x] 3. The `screenshot <file>` command; the `drive-browser` skill takes screenshots
- [x] The docs check names launch options missing from `README.md` and setting keys it names that do not exist: `readme-check`

## Phase 1: Text (current)

Milestone: a paragraph in a system font, crisp at any size.

- [x] UTF-8 decoding and encoding to the Encoding spec (U+FFFD per broken sequence): `repo-setup`
- [ ] Unicode data generated from the UCD
- [ ] TrueType/OpenType parser (`cmap`, `glyf`, `loca`, `hmtx`, `kern`, `GPOS` pairs)
- [ ] Glyph rasterizer with anti-aliasing (quadratic outlines, coverage), glyph cache; hot files at `-O2` in debug
- [ ] Latin shaping (kerning), line breaking (UAX 14)

## Phase 2: HTML

Milestone: every html5lib tree-construction test passing; a DOM dump of a saved page.

- [ ] Encoding sniffing and decoders (UTF-8, windows-1252, the Encoding spec's rules)
- [ ] HTML tokenizer (the spec's state machine), html5lib tokenizer tests
- [ ] Tree builder (insertion modes, adoption agency), DOM nodes, html5lib tree tests
- [ ] `--headless <file> --dump dom`: a page's DOM without a window

## Phase 3: CSS and the first layout

Milestone: a saved page, styled and scrollable; Acid1.

- [ ] CSS tokenizer and parser (Syntax 3)
- [ ] Selectors 4 matching (right to left, ancestor Bloom filter, rule buckets), the cascade, computed values
- [ ] Layout tree; block and inline formatting contexts, line boxes
- [ ] Paint into a display list, CPU rasterizer, reference pages (shared across machines, checked by the suite)
- [ ] `--dump layout` and `--dump png`, 800 by 600 by default, as Chrome and Ladybird
- [ ] F4 overlay: each frame's style, layout, paint and raster times
- [ ] A first browser UI (address bar, scrolling), drawn directly
- [ ] A benchmark: RAM and idle CPU over saved pages, tracked in the build log

## Phase 4: Network and navigation

Milestone: browsing Wikipedia and Hacker News without JS; Acid2.

- [ ] WHATWG URL parser
- [ ] TLS through a portable library, the OS's trust store; HTTP/1.1 client, redirects, connection reuse
- [ ] Inflate (gzip, deflate) and brotli by hand
- [ ] Cookies, HTTP cache, navigation, links, history, tabs
- [ ] PNG, JPEG, GIF decoders
- [ ] Floats, positioning, tables

## Phase 5: Ad blocker

Milestone: EasyList and EasyPrivacy blocking on real sites, microseconds per request measured.

- [ ] Filter list parser (Adblock Plus / uBlock Origin syntax), filter tests
- [ ] Token index (rarest token per filter), network blocking before the request leaves
- [ ] Cosmetic filters as a style sheet of their own in the style engine
- [ ] The compiled engine saved to disk; list updates; a blocked-count in the UI

## Phase 6: JavaScript engine

Milestone: a REPL; test262 pass rate tracked.

- [ ] Lexer and parser to an AST, test262 runner
- [ ] Register bytecode, interpreter, NaN-boxed values
- [ ] Pointer compression (32-bit offsets in one reserved block), weighed against NaN-boxing in the research first
- [ ] Shapes and inline caches
- [ ] The GC heap (mark and sweep), shared later with the DOM
- [ ] Built-ins (Object, Function, Array, String, Number, Math, JSON, Promise, Map, Set), regex engine

## Phase 7: JavaScript meets the page

Milestone: interactive sites (menus, forms, simple apps).

- [ ] Bindings generated from WebIDL, the DOM on the GC heap
- [ ] Events, the event loop, timers, microtasks
- [ ] The loop waits through the clock: a fake one jumps to the next timer (Chrome's virtual time); coarsened page time
- [ ] Hidden tabs, all of them when the window is minimised or covered: timers 1/s, 1/min after 5 min; no frames
- [ ] `fetch`, `XMLHttpRequest`, `localStorage`; a WPT subset

## Phase 8: Plugins

Milestone: example plugins working; Acid3.

- [ ] `plugin.json`, loading unpacked plugins, `--load-plugin`, reload on save
- [ ] Background scripts, content scripts in isolated worlds, permissions
- [ ] `browser.*`: tabs, storage, menus, network, ui; a plugin console; `plugins/examples/`

## Phase 9: GPU painting and compositing

Milestone: smooth scrolling at the screen's rate on long pages.

- [ ] Vulkan rasterizer for the display list, glyphs from the cache
- [ ] Layers, tiles, damage tracking, compositor scrolling

## Phase 10: Processes and sandbox

Milestone: a crashing page does not take down the browser.

- [ ] Renderer processes, capped, each one's cost measured; IPC over the message interfaces
- [ ] Background work under Windows EcoQoS (efficient cores, low priority)
- [ ] Sandboxed renderers: restricted tokens and AppContainer

## Phase 11: Modern CSS

Milestone: modern layouts render as in Chrome.

- [ ] Flexbox, grid
- [ ] Custom properties, media queries, transitions, animations, transforms
- [ ] Web fonts (WOFF2), bidi, HarfBuzz for complex scripts

## Phase 12: JavaScript speed

Milestone: JetStream and Speedometer measured against before.

- [ ] Baseline JIT (x86-64)
- [ ] Generational and incremental GC

## Phase 13: Polish

Milestone: uBlock Origin-level blocking.

- [ ] HTTP/2
- [ ] The browser UI in HTML and CSS, drawn by the engine (plugins add UI as HTML)
- [ ] Ad blocker v2: procedural cosmetics, scriptlets, redirects
- [ ] Sleeping tabs (scripts frozen, images and caches dropped), then discarded
- [ ] Game mode, switched by a button or hotkey: visible tabs throttled too (sound and video exempt), EcoQoS, a RAM cap
- [ ] Only if the switch gets forgotten: switching game mode on when a game runs (research how to detect one first)

## Phase 14: Media

Milestone: YouTube plays.

- [ ] Canvas 2D
- [ ] Video and audio (dav1d, libopus), WebP, AVIF
- [ ] WebGL

## Phase 15: Linux

Milestone: the browser builds, passes its tests and browses on Linux. It can move earlier whenever wanted: the engine is portable throughout, so this phase is `platform/` alone.

- [ ] CI on GitHub for Windows and Linux (build, tests, reference pages); Ubuntu under WSL2 for local runs
- [ ] `platform/` for Linux: window and input (SDL3), font discovery (fontconfig), trust store, executable memory
- [ ] Processes and the sandbox: Unix sockets, seccomp-bpf and namespaces
