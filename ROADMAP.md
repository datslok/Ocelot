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
- [x] `tools/docs_check.py`: layers, budgets, prose length, roadmap lines, paths, index, `Covers:`, repeated text, `--report`: `docs-check`
- [x] Claude Code hooks, so the hard rules a script can check are checked: `claude-hooks`
- [x] Source checks: OS headers only in `platform/`, formatting, no personal details in a commit: `source-checks`
- [x] Settings with `visit()`, `settings.cfg`, commands, `--send` over a named pipe: `settings-commands`, [plan](docs/research/SETTINGS_COMMANDS.md)
- [x] The clock (real and fake) and its commands, the `drive-browser` skill: `clock-and-driving`, [plan](docs/research/CLOCK_HEADLESS.md)
- [x] SDL3 window and input; a CPU pixel buffer presented only when it changed, no CPU when idle: `window`, [plan](docs/research/WINDOW.md)
- [x] `screenshot` from the pixel buffer, never the OS window: `screenshot`, [plan](docs/research/CLOCK_HEADLESS.md)
- [x] The docs check names launch options missing from `README.md` and setting keys it names that do not exist: `readme-check`

## Phase 1: Text (current)

Milestone: a paragraph in a system font, crisp at any size.

- [x] UTF-8 decoding and encoding to the Encoding spec (U+FFFD per broken sequence): `repo-setup`
- [x] Hook: a code commit on a feature branch changes `ROADMAP.md`; rule 2 names steps split midway: `roadmap-check`
- [x] The build log in parts of at most 30 KB, each checked (`docs/buildlog/`): `glyph-rasterizer`
- [x] Check: no character beyond ASCII inside a C++ literal in `src/` or `tests/`, escapes instead: `literal-check`
- [x] Builds and tests below normal priority, so calls and games keep the CPU: `low-priority-builds`
- [x] Unicode data generated from the UCD: `unicode-data`, [plan](docs/research/UNICODE.md)
  - [x] 1. `tools/fetch_ucd.py`: Unicode 18.0's `UCD.zip`, SHA-256 checked, unpacked beside SDL
  - [x] 2. `tools/generate_unicode.py`: code point tries (10:6 over the BMP, blocks shared) as C++, at build time
    - [x] 2a. `tools/code_point_trie.py`: the trie builder, every code point read back
    - [x] 2b. The C++ writer and reader `unicode/code_point_trie.h`, tests reading `tests/data/` files
  - [x] 3. `unicode/`: Line_Break, East_Asian_Width, General_Category, Extended_Pictographic; every code point checked
    - [x] 3a. The generator: ICU's block compaction, files listing every code point, one binary property, typed lookups
    - [x] 3b. The four tables built into `unicode/`, every code point checked against the UCD files
- [x] TrueType/OpenType parser (`cmap`, `glyf`, `loca`, `hmtx`, `kern`, `GPOS` pairs): `truetype`, [plan](docs/research/FONTS.md)
  - [x] 1. Test fonts: Ahem and DejaVu Sans fetched by SHA-256; `tools/dump_font.py` writes fontTools' values as test data
  - [x] 2. `text/`: a bounds-checked big-endian reader, the table directory, collections; `head`, `hhea`, `maxp`, `OS/2`
  - [x] 3. `cmap` formats 4 and 12, the subtable picked in the spec's order; every mapping checked against fontTools
  - [x] 4. `loca`, `glyf`, `hmtx`: simple and composite glyphs as quadratic outlines, with limits; every glyph checked
  - [x] 5. Kerning: `GPOS` pairs (Coverage, ClassDef, extension, GDEF marks), else `kern` format 0; every pair checked
    - [x] 5a. The dump: the script's kern lookups, every pair each one kerns, GDEF's glyph classes, `kern` pairs
    - [x] 5b. `GPOS`'s lists to the script's kern lookups; Coverage, ClassDef and GDEF's classes, each checked whole
    - [x] 5c. Pair lookups, formats 1 and 2, behind extensions or not, each checked whole; every DejaVu pair checked
    - [x] 5d. Kerning over a run: the script's lookups (else `DFLT`), in order; glyphs skipped by GDEF as flags say
    - [x] 5e. `kern` format 0, both headers, when `GPOS` has no `kern` feature for the script; every DejaVu pair checked
  - [x] 6. `platform/`: system fonts listed by DirectWrite, files mapped read-only; Windows' own fonts read in a test
    - [x] 6a. `MappedFile`: a file mapped read-only, its bytes a view; errors for a missing, empty or unreadable file
    - [x] 6b. DirectWrite's system font set as `{path, faceIndex}`, sorted; every face on the machine opened and read
- [x] Glyph rasterizer with anti-aliasing (quadratic outlines, coverage), glyph cache: `glyph-rasterizer`, [plan](docs/research/RASTERIZER.md)
  - [x] 1. Curves to lines in fixed point, each within 1/16 px of its curve (FreeType's rule); the error bounded in tests
  - [x] 2. Lines to an A8 mask: signed areas, a running sum, bands of 64 rows; checked against an exact area oracle
  - [x] 3. The glyph cache: face, size, glyph, 4 phases; a 2 MiB budget, least recently used out, counters
  - [x] 4. Blending: sRGB tables, Skia's gamma and contrast table as settings; text drawn in dark and light, references
    - [x] 4a. The sRGB curve; Skia's 8 gamma and contrast tables, `text.gamma` and `text.contrast`
    - [x] 4b. A glyph mask drawn into the pixel buffer in a colour, through the tables, damage recorded
    - [x] 4c. Reference pictures in DejaVu Sans: a test-only reader of our own PNGs, `image_compare`, a heatmap
      - [x] 4c1. A test-only reader of the PNGs we write (stored blocks only), every length and checksum checked
      - [x] 4c2. `image_compare` from GameEngine on pixel buffers: a tolerance, a share, a heatmap
      - [x] 4c3. Text lines in DejaVu Sans, light on dark and dark on light, against `tests/references/`; `reftest-save`
    - [x] 4d. A paragraph in Segoe UI, light on dark and dark on light, saved for comparing with Chrome by eye
  - [x] 5. Hot files at `-O2` in debug; microseconds a glyph measured
    - [x] 5a. `benchmarks/glyph_benchmark`: microseconds a glyph (flatten, fill, blend, cache hit), median of rounds
    - [x] 5b. `-O2` in debug not needed: a debug first paint of 300 glyphs takes about 4 ms
- [x] Line breaking (UAX 14) by Unicode's state machine: `line-breaking`, [plan](docs/research/LINE_BREAKING.md)
  - [x] 1. The PRI #555 draft files fetched by SHA-256 beside the UCD
  - [x] 2. Generated tables: a code point trie of the machine's symbols (their set expressions over the UCD), its transitions
  - [x] 3. The breaker: each break, allowed or mandatory, over UTF-16, one at a time; all of `LineBreakTest.txt` passing
  - [x] 4. Speed: one symbol a character measured against four property lookups
- [x] Latin shaping, what system fonts' text needs: `latin-shaping`, [plan](docs/research/SHAPING.md)
  - [x] 1. HarfBuzz as the tests' oracle; a run of text to glyphs, advances and kerning
    - [x] 1a. HarfBuzz 15.2.0 fetched by SHA-256, built from its one-file source as a library only the tests link
    - [x] 1b. `text::Shaper`: UTF-16 to glyphs, clusters, advances, kerning; symbol fonts' cmap; HarfBuzz's in every font
    - [x] 1c. The tests' text lines drawn shaped; their reference pictures saved again on the user's go
    - [x] 1d. HarfBuzz's fallbacks: missing spaces as the font's space, sized from the em; U+2011 as U+2010; ignorables hidden
  - [x] 2. Marks as HarfBuzz treats them
    - [x] 2a. Grapheme clusters: marks, ZWJ sequences, emoji modifiers, flag pairs, tags merged into the cluster before
    - [x] 2b. Glyph classes from General_Category when a font has no GDEF's, marks' advances zeroed
  - [x] 3. GSUB single, multiple and ligature substitutions: `ccmp`, `locl`, `rlig`, `liga`, `clig`
    - [x] 3a. GSUB read, its lookups picked as HarfBuzz: two stages, sorted, the language system by OpenType tag
    - [x] 3b. Glyphs that change: advances after substitution, classes updated; single and multiple substitutions
      - [x] 3b1. One glyph record from cmap to positions, for kerning too; advances read after substitution
      - [x] 3b2. Single and multiple substitutions in passes over two lists; classes updated; the features `Shaper::read` runs
    - [x] 3c. Ligatures: HarfBuzz's skipping (ZWJ skipped; ZWNJ, CGJ block), clusters merged, ligature ids and components
      - [x] 3c1. A growth cap as HarfBuzz's (512 x the run, at least 65536 glyphs): the lookup passing it undone, the rest not run
      - [x] 3c2. Canonical_Combining_Class in `unicode/`, HarfBuzz's modified classes; checked by HarfBuzz's mark order
      - [x] 3c3. Ligatures checked whole; matching (flag, ignorables, ZWJ, ZWNJ, CGJ), the first one wins, clusters merged
      - [x] 3c4. Ligature ids 1 to 7 and components as HarfBuzz's; parts of two ligatures never joined; classes after a ligature
    - [x] 3d. HarfBuzz's features on in the tests, ligature texts, every face; contextual ones known until piece 4
    - [x] 3e. Shaping speed: 5 to 10 x HarfBuzz's even kerning alone, so each cost found and fixed, one at a time
      - [x] 3e1. `bench-shaping`: ns a character, kerning alone and with substitutions, ours and HarfBuzz's, every face
      - [x] 3e2. Each stage timed alone (decoding, cmap, classes, substitution, advances, kerning) to find the costs
      - [x] 3e3. The fixes 3e2 points at, each measured: now 1.4 to 3.3 x HarfBuzz's; Calibri's `liga` left
        - [x] 3e3a. `ByteView`'s reads inline, the check kept, the throw out of line; measured again
        - [x] 3e3b. HarfBuzz's digest (3 x 64-bit masks): GSUB lookups and subtables that cannot match skipped
          - [x] 3e3b1. `GlyphDigest` and `Coverage::addTo`: never a false no, over every face's Coverage tables
          - [x] 3e3b2. Digests a subtable and lookup, a ligature's second glyphs; the run's digest; three skips
          - [x] 3e3b3. Measured by `bench-shaping` when the PC is free; `shaping.md`'s table
        - [x] 3e3c. The same digest for GPOS pair subtables (Calibri's kerning 61 ns a character)
          - [x] 3e3c1. Digests a pair subtable and lookup; a lookup skipped whole, a left glyph before its flag; tests
          - [x] 3e3c2. Measured by `bench-shaping` when the PC is free; `shaping.md`'s table
        - [x] 3e3d. A glyph's GDEF classes cheaper to read (already read once a glyph): 16 ns a character in Segoe UI
          - [x] 3e3d1. The mark attachment class read for marks alone, as HarfBuzz's `get_glyph_props`; measured
          - [x] 3e3d2. A 256-slot cache of non-marks' classes in the shaper, as HarfBuzz's (512 bytes); measured
        - [x] 3e3e. A cmap cache of 256 entries as HarfBuzz's (1 KB a shaper), the cache 3e3d2 makes
          - [x] 3e3e1. `CharacterMapCache`: found glyphs kept, as HarfBuzz; the shaper and bench use it; tests
          - [x] 3e3e2. Measured by `bench-shaping`: hits 8.5 ns, `get`'s `std::optional` stalls on the stack
          - [x] 3e3e3. `DirectMappedCache::get` as HarfBuzz's, a bool and the value by reference; measured again
        - [x] 3e3f. Pair subtables' Coverage and class caches as HarfBuzz's (first 8 a lookup, 512 bytes each)
          - [x] 3e3f1. A `MappingCache` each for Coverage index and both classes; tests over every face's pairs
          - [x] 3e3f2. Measured by `bench-shaping` when the PC is free; `shaping.md`'s table
  - [x] 4. GSUB contextual and chained contextual substitutions: `calt`, the rest of `ccmp` ([research](docs/research/CONTEXTUAL_SUBSTITUTION.md))
    - [x] 4a. A `GlyphBuffer` of input, output and `moveTo` as HarfBuzz's; piece 3's passes on it, results unchanged
      - [x] 4a1. The buffer, its tests; the shaper keeps one; the single, multiple and ligature passes on it
      - [x] 4a2. Measured by `bench-shaping` against before, when the PC is free
    - [x] 4b. Reading types 5 and 6, all three formats each; every lookup a rule names read too
      - [x] 4b1. A context subtable reader of all six formats, checked whole; hand-built fonts, DejaVu against fontTools
      - [x] 4b2. Lookups kept by index, the ones records name read from a work list; every system face reads
    - [x] 4c. Matching: input as ligatures, backtrack on the output, lookahead on the input; first rule wins
      - [x] 4c1. One input matcher for ligatures and rules (`match_input`), out of `ligation.cpp`; results unchanged
      - [x] 4c2. A rule matched: input, lookahead, backtrack (`context_match`'s skipping); first rule of a set wins
    - [x] 4d. Nested lookups under their own flag, HarfBuzz's length changes, nesting 64, a work budget
      - [x] 4d1. Single and multiple substitutions applied a glyph at a time on the buffer; results unchanged
      - [x] 4d2. A rule's records applied: nested lookups under their own flag, HarfBuzz's length changes, nesting 64; `calt` on
      - [x] 4d3. HarfBuzz's work budget; running out undoes the contextual lookup, as the cap and nesting do
        - [x] 4d3a. The budget's size; passes, nested lookups, skipped records and moved glyphs charged; tests
        - [x] 4d3c. A font doubling its lookup stops at the budget: 17 deep fit, 18 run out, as HarfBuzz
    - [x] 4e. Contextual lookups' digests checked; measured by `bench-shaping` when the PC is free
      - [x] 4e1. Hand-built: all three formats' digests from the first input Coverage, joined; skips; tests
      - [x] 4e2. Every system face: each glyph a contextual lookup's first input covers, its digest may have
      - [x] 4e3. Measured by `bench-shaping` when the PC is free; `shaping.md`'s table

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
