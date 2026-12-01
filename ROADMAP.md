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

**Status:** phases 0, 1 and 2 done; **phase 3, CSS and the first layout, is current.**

---

## Phase 0: Foundations (done)

Milestone: a window, driven from the command line.

- [x] Repo (private), `.gitattributes` (LF), CMake + Ninja presets (debug, release), `.clang-format` (1TBS): `repo-setup`
- [x] Our own test framework: tests register themselves, `CHECK` and `REQUIRE` print both values: `repo-setup`
- [x] The visible test runner (`tools/visible_tests.ps1`, a progress bar): `repo-setup`
- [x] `tools/docs_check.py`: layers, budgets, prose length, roadmap lines, paths, index, `Covers:`, repeated text, `--report`: `docs-check`
- [x] Claude Code hooks, so the hard rules a script can check are checked: `claude-hooks`
- [x] Source checks: OS headers only in `platform/`, formatting, no personal details in a commit: `source-checks`
- [x] Settings with `visit()`, `settings.cfg`, commands, `--send` over a named pipe: `settings-commands`, [plan](docs/research/SETTINGS_COMMANDS.md)
- [x] The clock (real and fake) and its commands, the `drive-browser` skill: `clock-and-driving`, [plan](docs/research/CLOCK_HEADLESS.md)
- [x] SDL3 window and input; a CPU pixel buffer presented only when it changed, no CPU when idle: `window`, [plan](docs/research/WINDOW.md)
- [x] `screenshot` from the pixel buffer, never the OS window: `screenshot`, [plan](docs/research/CLOCK_HEADLESS.md)
- [x] The docs check names launch options missing from `README.md` and setting keys it names that do not exist: `readme-check`

## Phase 1: Text (done)

Milestone: a paragraph in a system font, crisp at any size.

- [x] UTF-8 decoding and encoding to the Encoding spec (U+FFFD per broken sequence): `repo-setup`
- [x] Hook: a code commit on a feature branch changes `ROADMAP.md`; rule 2 names steps split midway: `roadmap-check`
- [x] The build log in parts of at most 30 KB, each checked (`docs/buildlog/`): `glyph-rasterizer`
- [x] Check: no character beyond ASCII inside a C++ literal in `src/` or `tests/`, escapes instead: `literal-check`
- [x] Builds and tests below normal priority, so calls and games keep the CPU: `low-priority-builds`
- [x] Unicode data generated from the UCD: `unicode-data`, [plan](docs/research/UNICODE.md)
- [x] TrueType/OpenType parser (`cmap`, `glyf`, `loca`, `hmtx`, `kern`, `GPOS` pairs): `truetype`, [plan](docs/research/FONTS.md)
- [x] Glyph rasterizer with anti-aliasing (quadratic outlines, coverage), glyph cache: `glyph-rasterizer`, [plan](docs/research/RASTERIZER.md)
- [x] Line breaking (UAX 14) by Unicode's state machine: `line-breaking`, [plan](docs/research/LINE_BREAKING.md)
- [x] Latin shaping, what system fonts' text needs: `latin-shaping`, [plan](docs/research/SHAPING.md)
- [x] The milestone's paragraph in the window, wrapped, at any size: `paragraph`, [plan](docs/research/PARAGRAPH.md)

## Phase 2: HTML (done)

Milestone: every html5lib tree-construction test (now kept in WPT) passing; a DOM dump of a saved page.

- [x] Encoding sniffing and decoders, the Encoding spec's rules: `encoding`, [plan](docs/research/ENCODING.md)
- [x] HTML tokenizer (the spec's state machine), html5lib tokenizer tests: `html-tokenizer`, [plan](docs/research/HTML_TOKENIZER.md)
- [x] Tree builder (insertion modes, adoption agency), DOM nodes, WPT's tree tests: `html-tree-builder`, [plan](docs/research/TREE_BUILDER.md)
- [x] A late `<meta charset>`: scanning the head first, as Blink, WebKit, Ladybird: `late-meta-charset`, [plan](docs/research/LATE_META.md)
- [x] `--headless <file> --dump dom`: a page's DOM without a window: `headless-dump-dom`, [plan](docs/research/HEADLESS_DOM.md)

## Phase 3: CSS and the first layout (current)

Milestone: a saved page, styled and scrollable; Acid1.

- [x] A saved page on screen, styled by the spec's defaults only: `page-on-screen`, [plan](docs/research/FIRST_LAYOUT.md)
  - [x] 1. Computed style: shared groups, inheritance, HTML §15.3's defaults as a table by tag name, `em` and keywords
  - [x] 2. The box tree (anonymous blocks, a block inside an inline as one item) and `--dump layout`, 800 by 600
  - [x] 3. Block layout: widths, auto heights, margin collapsing, 1/64 px units
  - [x] 4. Lines across fonts, painted into a display list on the CPU; `ocelot.exe <file>` shows the page
    - [x] 4a. Fonts for styles: generic family, bold and italic to Windows' font files, each loaded once and shared
    - [x] 4b. Lines: an inline context's text collapsed as one string, shaped by font runs, wrapped; br and pre
      - [x] 4b1. Gathering: the text as one string with items, white space collapsed across elements, breaks found
      - [x] 4b2. Lines: font runs shaped once, filled greedily, line heights and baselines; text runs in the dump
    - [x] 4c. Paint: a display list of rects and glyph runs, drawn on the CPU; `ocelot.exe <file>` shows the page
      - [x] 4c1. The display list: Appendix E's order, plain commands in one buffer, glyphs aside, page coordinates
      - [x] 4c2. CPU raster: a damaged rect replayed from the list, commands found by top edge, glyphs by the cache
      - [x] 4c3. The window: `ocelot.exe <file>` laid out at its width and painted, again on resize; paragraph view goes
    - [x] 4d. A block inside an inline collapses its margins with those around it, [plan](docs/research/BLOCK_IN_INLINE.md)
  - [x] 5. View source: `view-source:<file>` and Ctrl+U show the page's text, [plan](docs/research/VIEW_SOURCE.md)
    - [x] 5a. The source as a document: the file's bytes decoded as parsing did, in a `pre`; headless dumps too
    - [x] 5b. A document's schemes: pages light, the source the user's scheme, replacing the fixed `pageColorScheme`
      - [x] 5b1. `color-scheme` values, §2.3's used scheme, HTML's meta rule for a page's supported schemes
      - [x] 5b2. Styles, canvas and window in the used scheme; the source's meta `light dark`; a switch restyles
    - [x] 5c. Tab stops in preserved white space: 8 spaces' width, 4 in the source, [plan](docs/research/TAB_STOPS.md)
      - [x] 5c1. `tab-size`, inherited, 8; a view-source document's flag and sheet: `tab-size: 4`, as Chromium's
      - [x] 5c2. Tab stops while lines fill: from the content edge, 0.5ch, no glyph; only a line's tabs walked
    - [x] 5d. Ctrl+U: a key mapped to the `view-source` command, toggling between the page and its source
  - [x] 6. `--dump png` and reference pages, shared across machines and checked by the suite, fuzzy as WPT's, [plan](docs/research/REFTESTS.md)
    - [x] 6a. `--headless <file> --dump png <out>`: the 800 by 600 viewport painted as the window does, as a PNG
    - [x] 6b. WPT's fuzzy meta parsed and checked as wptrunner's `check_pass`, exact without one
    - [x] 6c. `tests/pages/`: tests and their `rel=match` and `mismatch` references rendered and compared by the suite
  - [x] 7. Scrolling: the kept pixels moved, only the exposed strip painted, [plan](docs/research/SCROLLING.md)
    - [x] 7a. The position: the scrolling area from layout, clamped; `scroll-to`, `scroll-by`, `scroll` commands
    - [x] 7b. The blit: the buffer's pixels moved in place, the strips painted, whole past half the window
    - [x] 7c. Keys and the wheel: arrows, pages, Space, Home and End; the OS's wheel lines; one scroll a frame
- [x] Shift+wheel scrolls sideways, as Chrome and Firefox on Windows: `shift-wheel`, [plan](docs/research/SCROLLING.md)
- [ ] CSS tokenizer and parser (Syntax 3); HTML's sheet parsed from its text: `css-syntax`, [plan](docs/research/CSS_SYNTAX.md)
  - [x] a. Tokenizer: preprocessing, 16-byte tokens over UTF-16, values on request, rewinding; css-parsing-tests' tokens
  - [ ] b. Parser: a token stream (one cached token, marks), our entry points, nested block contents, declarations as ranges
    - [x] Token stream: the index an offset in the text, marks a stack of offsets, the last token kept
    - [ ] Consume steps: rules with prelude ranges, declarations as ranges, nesting; entry points; css-parsing-tests
  - [ ] c. Property values: our 17 longhands and the margin and padding shorthands HTML's sheet writes
  - [ ] d. HTML's sheet as text: a generated `.cpp` from a checked-in `html.css`, parsed once a process, tested
- [ ] Selectors 4 matching (right to left, ancestor Bloom filter, rule buckets), the cascade, computed values; the table gone
- [ ] View source coloured by the parser's tokenizer, line numbers, a wrap setting: [plan](docs/research/VIEW_SOURCE.md)
- [ ] A word cache per font, as Firefox's: words up to 32 characters, a budget in the settings: `word-cache`
- [ ] Dirty style and layout, a layout cache by constraint space: a change costs what changed
- [ ] F4 overlay: each frame's style, layout, paint and raster times
- [ ] A first browser UI (address bar), drawn directly, designed from [the UI research](docs/research/BROWSER_UI.md)
  - [ ] Smooth scrolling on the engine's clock, off when Windows' animations are off, [notes](docs/research/SCROLLING.md)
- [ ] A benchmark: RAM and idle CPU over saved pages, tracked in the build log

## Phase 4: Network and navigation

Milestone: browsing Wikipedia and Hacker News without JS; Acid2.

- [ ] WHATWG URL parser
- [ ] TLS through a portable library, the OS's trust store; HTTP/1.1 client, redirects, connection reuse
- [ ] Inflate (gzip, deflate) and brotli by hand
- [ ] Cookies, HTTP cache, navigation, links, history, tabs
- [ ] Private windows: nothing to disk (history, cookies, cache, storage in memory, dropped on close), research first
- [ ] PNG, JPEG, GIF decoders
- [ ] CJK decoders (EUC-JP, Shift_JIS, ISO-2022-JP, EUC-KR, gb18030, Big5) and legacy encoders for URLs and forms
- [ ] Web fonts; glyphs flagged as overlapping drawn 4 × 4, as FreeType ([plan](docs/research/RASTERIZER.md))
- [ ] Latin shaping, the rest, for pages and their fonts: `latin-shaping-2`, [plan](docs/research/SHAPING.md)
  - [ ] 1. The work budget's other charges: skipped runs (1 in 32), a ligature's walk back, renumbered marks, cluster merges
  - [ ] 2. GPOS mark attachment (`mark`, `mkmk`), HarfBuzz's fallback placement, composing marks the font has
  - [ ] 3. Variation sequences: a base and its variation selector as one glyph by cmap format 14, as HarfBuzz
  - [ ] 4. GPOS single and contextual positioning (types 1, 7, 8) in `kern`, `calt` and the rest; Bahnschrift's hyphen
  - [ ] 5. Contextual speed-ups as HarfBuzz: format 2's classes kept in the buffer, big rule sets match two glyphs first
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
- [ ] Shadow DOM; the parser's declarative shadow roots and `<template for>` content patching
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
- [ ] CPU-only drawing in game mode (no VRAM, no GPU contention), decided by measuring with a game running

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
- [ ] Forced darkening, a setting: pages declaring no scheme recoloured dark, research first (Chrome's, Dark Reader)

## Phase 12: JavaScript speed

Milestone: JetStream and Speedometer measured against before.

- [ ] Baseline JIT (x86-64)
- [ ] Generational and incremental GC

## Phase 13: Polish

Milestone: uBlock Origin-level blocking.

- [ ] HTTP/2
- [ ] The browser UI in HTML and CSS, drawn by the engine (plugins add UI as HTML)
- [ ] Ad blocker v2: procedural cosmetics, scriptlets, redirects (`docs/research/ANTI_ADBLOCK.md`)
  - [ ] 1. uBO's scriptlets and redirects as its own JS, run before any page script
  - [ ] 2. Rewriting matched requests and responses in the network layer; HTML filtering in the tokenizer
  - [ ] 3. Native versions of the five scriptlets that cover 80% of rules, checked against uBO's
- [ ] Sleeping tabs (scripts frozen, images and caches dropped), then discarded
- [ ] Game mode, switched by a button or hotkey: visible tabs throttled too (sound and video exempt), EcoQoS, a RAM cap
- [ ] Only if the switch gets forgotten: switching game mode on when a game runs (research how to detect one first)

## Phase 14: Media

Milestone: YouTube plays.

- [ ] Canvas 2D
- [ ] Video and audio (dav1d, libopus), WebP, AVIF
- [ ] Research: skipping ads stitched into a stream on the server (`docs/research/ANTI_ADBLOCK.md`)
- [ ] WebGL

## Phase 15: Linux

Milestone: the browser builds, passes its tests and browses on Linux. It can move earlier whenever wanted: the engine is portable throughout, so this phase is `platform/` alone.

- [ ] CI on GitHub for Windows and Linux (build, tests, reference pages); Ubuntu under WSL2 for local runs
- [ ] `platform/` for Linux: window and input (SDL3), font discovery (fontconfig), trust store, executable memory
- [ ] Processes and the sandbox: Unix sockets, seccomp-bpf and namespaces
