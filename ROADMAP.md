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

**Status:** phases 0 and 1 done; **phase 2, HTML, is current.**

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

## Phase 2: HTML (current)

Milestone: every html5lib tree-construction test (now kept in WPT) passing; a DOM dump of a saved page.

- [x] Encoding sniffing and decoders, the Encoding spec's rules: `encoding`, [plan](docs/research/ENCODING.md)
  - [x] 1. Labels and get an encoding, the BOM sniff, the decoder interface, UTF-8 decoded to UTF-16
  - [x] 2. Single-byte decoders generated from the spec's indexes; UTF-16BE/LE, x-user-defined, replacement
  - [x] 3. The prescan, the sniffing order, windows-1252 as the fallback setting; html5lib's encoding tests
- [x] HTML tokenizer (the spec's state machine), html5lib tokenizer tests: `html-tokenizer`, [plan](docs/research/HTML_TOKENIZER.md)
  - [x] 1. Preprocessing; data, tag, attribute, comment, DOCTYPE, PI states; the html5lib runner, tests without references
  - [x] 2. Character references: a sorted table generated from `entities.json`, the named and numeric states
  - [x] 3. RCDATA, RAWTEXT, script data, PLAINTEXT, CDATA: all 7046 runs passing, each also fed in chunks
    - [x] a. Runs fed in pieces of 1, 2 and 3; RCDATA, RAWTEXT, PLAINTEXT and the appropriate end tag
    - [x] b. Script data, escaped and double-escaped
    - [x] c. CDATA sections, opened only when the tree builder says foreign content
- [x] Tree builder (insertion modes, adoption agency), DOM nodes, WPT's tree tests: `html-tree-builder`, [plan](docs/research/TREE_BUILDER.md)
  - [x] 1. DOM nodes in a per-document arena, the known names table, the tree printed in the tests' format
  - [x] A test program per layer, `dom_tests.exe` first: links in seconds, so a plant loop stays fast
  - [x] 2. WPT's tree tests fetched and run; initial to in body, text, after body; quirks from the DOCTYPE
    - [x] a. WPT's 62 `.dat` files fetched at a pinned commit, each checked
    - [x] b. The `.dat` reader and runner; the names of passing tests kept in a list that may only grow
    - [x] c. Initial to in body, text, after body: 2182 of 3898 WPT runs pass
    - [x] d. Quirks from the DOCTYPE
  - [x] 3. Formatting elements: the active list, Noah's Ark, the adoption agency
    - [x] a. The list of active formatting elements: markers, Noah's Ark, clearing to the last marker
    - [x] b. In body's formatting start tags, its markers, reconstructing the active formatting elements
    - [x] c. The adoption agency, for formatting end tags and any other end tag
  - [x] 4. Tables: their seven modes and foster parenting
    - [x] a. Foster parenting, in body's table, in table and in table text, resetting the insertion mode
    - [x] b. In table body, in row, in cell
    - [x] c. In caption, in column group
  - [x] 5. Templates, framesets; `selectedcontent` copying the selected option (8 WPT runs)
    - [x] a. Templates: contents in an inert document, in head's template tags, the stack of template modes, in template
    - [x] b. Framesets: in frameset, after frameset, after after frameset, in body's frameset start tag
    - [x] c. `selectedcontent` copying the selected option: [research](docs/research/SELECTEDCONTENT.md)
      - [x] 1. The DOM's connected, inserting a fragment, cloning a subtree (a template's contents too), replace all
      - [x] 2. Element steps from insert, remove and attribute appends; option and select: nearest select, selectedness
      - [x] 3. `selectedcontent`: post-connection, children parsed, a microtask queue, disabledness, the copy; 8 WPT runs
  - [x] 6. Foreign content: SVG and MathML, the adjustment tables, the tokenizer's CDATA flag: [research](docs/research/FOREIGN_CONTENT.md)
    - [x] a. In body's `<math>` and `<svg>`: the SVG, MathML and foreign attribute tables, self-closing
    - [x] b. The dispatcher, integration points, the foreign rules, the SVG tag name table, the CDATA flag
  - [x] 7. Fragment parsing, the depth limit of 512: all 1967 tests without JS passing: [research](docs/research/FRAGMENTS.md)
    - [x] a. `parseFragment`: the temporary document, the redirection map, the fragment cases; the WPT runner's fragments
    - [x] b. Blink's depth limit of 512: past it elements become siblings at the deepest level; our own tests
- [x] A late `<meta charset>`: scanning the head first, as Blink, WebKit, Ladybird: `late-meta-charset`, [plan](docs/research/LATE_META.md)
  - [x] a. The head scan: our tokenizer until out of the head past 1 KB, in the prescan's place; html5lib's 7 waiting
  - [x] b. The tree builder's meta: change the encoding's steps 1 to 4; a meta the scan missed ignored with a note
- [x] `--headless <file> --dump dom`: a page's DOM without a window: `headless-dump-dom`, [plan](docs/research/HEADLESS_DOM.md)
  - [x] a. `parseDocumentBytes`: sniff (a whole local file valid UTF-8 is UTF-8), decode and parse in 64 KiB chunks
  - [x] b. `--headless <file> --dump dom <out>`: the options, the run in `app/`, a saved page against its dump

## Phase 3: CSS and the first layout

Milestone: a saved page, styled and scrollable; Acid1.

- [ ] CSS tokenizer and parser (Syntax 3)
- [ ] Selectors 4 matching (right to left, ancestor Bloom filter, rule buckets), the cascade, computed values
- [ ] Layout tree; block and inline formatting contexts, line boxes
- [ ] A word cache per font, as Firefox's: words up to 32 characters, a budget in the settings: `word-cache`
- [ ] Paint into a display list, CPU rasterizer, reference pages (shared across machines, checked by the suite)
- [ ] `--dump layout` and `--dump png`, 800 by 600 by default, as Chrome and Ladybird
- [ ] F4 overlay: each frame's style, layout, paint and raster times
- [ ] A first browser UI (address bar, scrolling), drawn directly, designed from [the UI research](docs/research/BROWSER_UI.md)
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
