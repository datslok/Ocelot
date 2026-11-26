# Build log

When each roadmap item was built, why, what was measured, and what was tried and dropped, grouped by phase. Numbers are as measured then.

When a roadmap item is ticked off, add its story here in the same branch (at most 10 bullets a branch).

---

## Planning (Nov 25, 2026)

- Chose to write everything by hand, the JS engine included (the user's pick over a Chromium shell or a borrowed JS engine). Not by hand: TLS (a library), complex-script shaping (HarfBuzz), media codecs, WebP and AVIF (`docs/research/BROWSER_PLAN.md`).
- Windows first, Linux later, no macOS: so TLS is a portable library rather than Schannel, OS code stays in `platform/`. Built on Windows only until a Linux phase at the end (movable earlier); no Linux CI or WSL until then. The repo is private.
- From GameEngine's skills, hooks and build log: hooks and the docs test in phase 0, a `drive-browser` skill, a headless engine, a fake clock, reference pages from the CPU rasterizer shared across machines, an F4 overlay; LF instead of CRLF, designated initializers (`docs/research/FROM_GAMEENGINE.md`).
- Code style, the user's ask: readable by humans, short and concise, the one true brace style; enforced by `.clang-format` and a hook rather than by review. GameEngine's block comment above every function became a short why-comment only where the name does not say it.
- Docs kept small from day one (GameEngine spent phase 19 cutting CLAUDE.md from 103 KB to 5.5 KB): its checks ported to `tools/docs_check.py` (Python, so docs-only commits need no build), the vanished-facts hook, and skills `docs-review` and the new `compact-docs`.
- CMake + Ninja over a makefile: GameEngine's no-op `make` takes about 0.75 s at 658 files and grows with every file (Chromium's reason for Ninja), and gives no `compile_commands.json` (its VS Code error squiggles are switched off). Chosen over Meson: SDL3 and BoringSSL are CMake projects and Ladybird uses it; CMake files only list targets, logic goes in `tools/`.
- Named **Ocelot** (the user's pick, a cat like their ChatApp's logo). Checked: a small, apparently abandoned C# Windows browser of that name on SourceForge, no major browser or engine; one live "OCELOT" US mark (Ocelot Technologies, class 42, 2022) worth a proper check before any public release.
- Plugins: a JavaScript API shaped like WebExtensions, our own and smaller.

## Phase 0: Foundations

### `repo-setup` (Nov 25, 2026)

- CMake 4 scans every file for C++ modules unless `CMAKE_CXX_SCAN_FOR_MODULES` is off; its Release type adds `-DNDEBUG` unless the preset sets the flags itself (rule 3). `std::print` needs `stdc++exp` on MinGW, so `std::puts` for now.
- Our own test framework rather than plain `assert`: a failed check prints both values and the test goes on; 5 planted bugs caught. Decoded text prints as `[U+0061 U+FFFD]`, since a run of printed U+FFFD glyphs cannot be counted.
- UTF-8 decoder to the Encoding spec, in `base` (the first engine library). Output is code points (`std::u32string`): what fonts, shaping and line breaking need. Stored DOM and JS strings will likely be 8-bit or UTF-16 like Chromium (JS strings are UTF-16), to be researched in phase 2; that output comes from the same state machine.
- Differs from the spec once: at the end of input the decoder clears all its state, not only bytes needed, so one decoder can start a new stream. 5 planted bugs caught (overlong `E0 80 AF` gave `/`, a surrogate slipped through, a skipped byte ate the next letter).
- The visible test runner, GameEngine's: `tools/visible_tests.ps1` runs the tests in a window of their own with a scrolling progress bar, weighted by last run's time per test (the UTF-8 round trip is 99.8% of the run, so a bar by count would sit at 97%). The bar writes to `CONOUT$`, so no OS header outside `platform/`.
- On a failure the window stays open: closing on any key failed, as the window takes the keyboard when it opens and the user's typing closed it at once. Now only its close button or 60 s; the tests' exit code goes to a file first, since a closed window reports its own. 9 planted bugs caught in the bar's logic.

### `docs-check` (Nov 25, 2026)

- `tools/docs_check.py`, GameEngine's 917-line C++ docs test ported to Python, so a docs-only change needs no build: budgets, long lines in rule files, roadmap steps, paths, the index, `Covers:` lines, layers, 12-word repeats, and `--report` (dates, timings, names the code lacks). 47 tests, 36 planted bugs caught.
- Changed from GameEngine: `Covers:` lines must claim `tests/` and `tools/` too, not only `src/`; folders in `docs/LAYOUT.md`'s table may be named before they exist (rules name `platform/`); hex numbers (`BF`) are not names; a name is warned of once per span; the check's own tests are not counted as code, as they hold made-up names.
- The first real run found 26 problems: 21 planned folders, `windows.h` (now `<windows.h>`), 3 code files with no architecture doc (now `build.md` and `docs-check.md`), and the pitch repeated in CLAUDE.md and README (README is its home now).
- Python's bytecode cache hid a planted bug: a plant of the same size in the same second (12 to 11) looked unchanged, so the old code ran. Plants now delete the cache and run with `-B`.

### `lightweight-research` (Nov 25, 2026)

- The user games with the browser open, so a new principle: light on RAM, no CPU when idle, hidden tabs nearly free (`docs/research/LIGHTWEIGHT.md`). Rule 15 now asks each plan for its RAM and CPU cost, idle and background included.
- Changed plans: the window presents only when something changed (was each frame, as in GameEngine); renderer processes are capped and measured (was one per site, Chrome's model, about 10-13% more memory in 2018); pointer compression is to be weighed against NaN-boxing in phase 6.
- New steps: a RAM and idle-CPU benchmark (phase 3), hidden-tab timer throttling (phase 7), EcoQoS for background work (phase 10), sleeping and discarded tabs and a game mode with a RAM cap (phase 13).
- Gaming without detecting games (the user's pick; its own branch, `game-mode-plan`): a minimised or covered window throttles every tab, which covers most gaming for free; then a manual game-mode switch for a visible second-monitor tab, EcoQoS and a RAM cap. Detection only if the switch gets forgotten, as it is guesswork on Windows (borderless games, full-screen video).

### `claude-hooks` (Nov 25, 2026)

- GameEngine's hooks ported to `tools/hooks/claude_hooks.py`: forbidden flags, the branch flow, slow runs asking first, vanished doc facts, the docs reminder, leftover copies, and formatting each edited C++ file. 33 tests, 28 planted bugs caught; the suite now runs them and the docs check's own 48 tests, which it had skipped.
- Stricter than GameEngine, the user's pick: every commit on `main` is blocked, docs-only ones too, as every change so far went through a branch. `-Ofast` is forbidden too, since it turns `-ffast-math` on.
- GameEngine's command reading deleted quoted text, so `CXXFLAGS="-O2 -DNDEBUG"` passed; quoted text is now masked while splitting and kept for the flag search, and a quoted program path (`& "build/release/ocelot.exe"`) keeps its name.
- The docs reminder moved from PowerShell into the same Python script, reusing the docs check's `Covers:` lines and current docs rather than parsing them again. On its first live commit it named `docs-check.md`, rightly: the doc did not say the suite runs its tests.
- clang-format 23 split `"\xE2\x82" "a"` across lines (the literal is split so the `a` is not read into the hex escape); `BreakAdjacentStringLiterals: false` keeps it whole, and every C++ file already matched otherwise.
- PowerShell 5.1 wraps a program's stderr in error records, which cluttered the suite's log with `NativeCommandError`; the Python tests now report on stdout.

### `source-checks` (Nov 25, 2026)

- Hosted CI dropped for now, the user's call: nobody else builds or contributes yet and the suite already runs before each commit, so CI would mostly repeat it. A runner on the user's PC would cost CPU while gaming, and GitHub warns against one on a public repo. GitHub CI for Windows and Linux moved to phase 15; the two checks CI would have added joined the suite.
- OS, SDL and GPU headers only in `platform/`: one list in the docs check, sharing the layers check's include reader. 5 tests; a plant dropping the `win*` headers caught by 2.
- `tools/format_check.py` catches C++ files edited by hand; the hook's notion of our files and where clang-format is moved into it. The batch test first missed a plant skipping the last batch, as its unformatted file did not sort last; fixed, then 4 tests caught it.
- The personal check is git's own hooks, not a Claude hook: a Claude hook sees only Claude's commits, and before `git add` has run. Generic patterns (home folders, emails) sit in the repo; one's own words in `~/.ocelot-private.txt`, outside it. 17 tests, 2 plants caught; a throwaway repo confirmed git refuses a bad file and a bad message.
- Its first scan of the repo found only its own comments (home-folder and email examples), now placeholders; every file and every commit message in the history was clean. The docs check now skips `~/` spans, which are never repo paths.

### `settings-commands` (Nov 25, 2026)

- GameEngine's settings visitor, settings file and command registry held up against Chromium, Firefox, Ladybird and Servo (`docs/research/SETTINGS_COMMANDS.md`) and were ported, with two of Chromium's ways added: unknown keys kept on save (Ladybird drops them) and saves through a temp file renamed over the old.
- Changed from GameEngine: text settings (quoted in the file, typed plain in `set` and `--set`), 64-bit integers, no `float` (it saved as `0.10000000149011612`), keys and case ASCII-only rather than the C locale's.
- The command socket became a named pipe for the current user: any web page can send requests to a port on 127.0.0.1 (Chrome asks first only since Chrome 142), and GameEngine's line protocol was safe from them only because no command is named `GET`. Messages replaced "reply until close"; a thread asleep on the pipe replaced polling each frame. A waiting copy: no CPU, about 12 MB of RAM.
- The first end-to-end run found `save-settings` writing `--pipe claude` into `settings.cfg`, so the user's next start would have used Claude's pipe; what the launch options give is now left out of saves, as Chromium keeps its command line layer apart.
- A race: `quit`'s reply was cancelled by the stop that followed it, 10 runs in 30; a reply once given is now always sent.
- A planted bug hung the suite for 300 s instead of failing it (a client waiting on a line never answered); each pipe test now declares its replies before its server and waits 10 s at most.
- 86 tests (36 before, 122 now), 24 planted bugs caught; two tests were too weak and were tightened (a batch, a backslash in a pipe name). clang-format chops long runs of adjacent string literals inside calls, so long expected texts join with `+`.
- The Stop hook looks for `--pipe claude` (or `claude-<something>`) instead of `--port 47620`.

### `clock-and-driving` (Nov 25, 2026)

- The step was split, the user's pick: the clock, its commands and `drive-browser` now; `--headless --dump` moves to phases 2 and 3 and `screenshot` with `--hidden` to after the window, as each headless mode shows something the engine already makes (Ladybird's way) and none existed yet (`docs/research/CLOCK_HEADLESS.md`).
- `core::Clock` holds a monotonic and a wall clock, as Chromium's `Clock` and `TickClock` and HR-Time keep them apart; the fake one is Chromium's `SimpleTestTickClock`, its date at 2000-01-01 so `Date.now()` is the same every run. Waiting through the clock (Chrome's virtual time) waits for the first timers, phase 7.
- Rule 10 is now checked: the docs check names any read of the OS's clock in `src/` outside the clock's files and `platform/`.
- `clock` and `advance <ms>` (fractions rounded to the microsecond), `--fake-clock` a launch option, never a setting. Driven end to end on hidden copies, fake and real.
- The `drive-browser` skill runs each copy in a scratchpad folder of its own, so it never reads the user's `settings.cfg`; its example was run word for word.
- 13 C++ tests (122 before, 135 now) and 3 for the check; 10 planted bugs caught after two tests were made stricter (a name test that never took the shape the guard keeps out, a rounding test whose step cut and rounded alike). A commit chained with `;` went in with the docs check failing; commits chain with `&&` again.

### `window` (Nov 25, 2026)

- Researched first (`docs/research/WINDOW.md`): SDL's wait truly sleeps, but `timeBeginPeriod(1)` by default and a 1 ms poll before any window exists; the window surface (GDI, damaged rects only) over a Direct3D renderer, as Chromium's software path; the user picked a pinned SDL built from source, our own pixel buffer, and `--hidden` in this step.
- SDL 3.4.20 fetched by `tools/fetch_sdl.py`, checked against GitHub's SHA-256, built static with only video and render: 13 s to build, a minute to configure. Unpacking into a folder then renaming it failed with "Access is denied" (the virus scanner reading the new files); it now unpacks in place with a stamp written last.
- Rects, damage and the pixel buffer in `base/`: up to 8 damage rects, overlapping or touching ones merged, as between Chromium's one rect and Firefox's region. 19 tests (154 now), 9 plants caught; a plant doing intersection's sums in 32 bits gave the right answer by wrapping twice, so the plant became a 32-bit end comparison, caught by a new test. `Rect`'s formatter had to be a template for the test framework to print it.
- `platform::Window` and `--hidden` together, so Claude's copies never show a window. The main loop sleeps in SDL's wait; the pipe wakes it with one user event, wakes before a wait folded into one by an atomic flag. A hidden copy idle: 0.08 s of CPU after start-up, 3.3 MB private memory.
- 6 tests (160 now), 5 of 6 plants caught. Not caught: dropping the flag that folds wakes, as one wait already folds duplicates, so only SDL's queue (not visible through our interface) would show it. The timer-resolution hint has no test either; substep 7 measures wakes. A plant ignoring `--hidden` showed the test's window for a moment.
- Showing pixels: damaged rects copied into SDL's window surface (GDI), a resize shown whole, a drag repainted from an event watch on SDL's live-resize expose. `SDL_ConvertPixels` with one format and matching pitches copies height times the pitch in one go: a 2 by 2 rect overwrote 640 pixels, caught by the test; rows of our own format are now copied by hand.
- `app::Picture` paints the background (`window.background.*`, live) and presents only what changed. 8 tests (168 now), 6 plants caught; leaving out the clip to the window crashed the tests. A hidden copy idle: 0.03 s of CPU, 9.3 MB private, two 3.1 MB pictures of it.
- Input as our own events (keys as HID usages, text, pointer, wheel), sent through SDL by `simulate` in the tests; `window.printInput` prints them. SDL's key codes apply no modifiers by default, so `character` is unshifted. 6 tests (174 now), 8 plants: Escape kept as a character was missed until a test pressed it; simulated text never freed is not visible to a test, only to memory.
- Dark by default, the user's pick of the spec's way over forced darkening (`docs/research/COLOR_SCHEME.md`): `appearance.colorScheme` replaced `window.background.*`; Chromium's `#121212` over Firefox's `#1C1B22`, which leans purple. 2 tests (176 now), 4 plants caught. A clean rebuild showed `-Wmissing-field-initializers` from step 6 (a struct field without a default, SDL's C structs filled by designated initializers), missed by grepping only for errors; both builds have none now.
- The colour lagged behind the edge while resizing (the user's eye): only SDL's 10 ms drag ticks repainted, so a grown strip waited unpainted. Now every `EXPOSED`, from `WM_PAINT` too, repaints at once inside the window procedure, and the loop no longer repaints on it; the user saw no lag after. 1 test, 2 plants caught (the ticks alone, a second paint).
- Idle measured on a hidden copy at 1024 by 768 (release), 30 s after 5 s to settle: 0 ms of CPU, 1 context switch across its kept threads (about 0.03 a second), 9.1 MB private, 23.9 MB working set. Summing the process's switches at two moments first gave -19: two of Windows' own pool threads ended meanwhile, taking their counts; switches are now summed per thread present both times, from Windows' raw `ContextSwitchesPersec` counters (the count Chromium's `IdleWakeups` reads).

### `screenshot` (Nov 25, 2026)

- Screenshots as PNG, as WebDriver, Chrome, Firefox and Ladybird give them; stored (uncompressed) deflate blocks for now, the user's pick, as real compression is phase 4's work. `image/` moved to layer 3, above the `compression/` PNG needs.
- CRC-32 in `base/`, zlib's stored stream and Adler-32 in `compression/`. 8 tests (184 now), 6 plants caught. My own guess at a long run's Adler-32 was wrong; Python's zlib gave the value, and opened the expected streams.
- The PNG writer in `image/`: 8-bit RGB, filter 0, one IDAT of stored blocks. Its two-pixel test compares byte for byte with a file made by Python (zlib level 0 writes the same blocks); a 300 by 200 gradient over three blocks passed Python's check of every CRC and pixel. 3 tests (187 now), 5 plants caught.
- `screenshot <file>` in `app/`, painting what an earlier command changed before saving. A hidden copy at 400 by 300 saved `#121212` dark and white light, looked at by eye. 3 tests (190 now), 3 plants caught (one by the standard library's assertion aborting the run).

### `readme-check` (Nov 25, 2026)

- The user asked whether anything keeps the README true; nothing checked its content against the program. The user picked the docs check reading the program's own lists (option A) over a C++ test reading the README: options from `launch_options.cpp`'s printed list, keys from the settings-keys test.
- 6 tests (62 for the docs check now), 4 of 5 plants caught; a guard skipping the check without the program's files was dead code (nothing to compare reports nothing anyway) and was removed. Planted in the real README, a missing `--hidden` row and a misspelt key were both named with their line.

### `unicode-data` (Nov 25, 2026)

- Researched first (`docs/research/UNICODE.md`): Unicode 18.0 is out while Chromium and SpiderMonkey sit on 17 through ICU; phase 1's line breaking needs four properties; ICU's two-stage trie holds one in 5 to 20 KB. The user's picks: Unicode 18.0, its files downloaded by pinned checksum at configure time (not committed).
- `tools/fetch.py` now holds what SDL's script had (download, checksum, stamp, `.tar.gz`) and unpacks `.zip`; `fetch_sdl.py` and `fetch_ucd.py` keep only their version, checksum and URL. Unicode publishes no checksum: the pinned one is the first download's, its 5657953 bytes matching the research agent's separate download.
- 7 tests, 5 of 6 plants caught. A zip name with a backslash looked untested: Python's `ZipInfo` turns `\` into `/` on Windows, both when a test writes a name and when a zip is read, so the code's own backslash handling guarded nothing and was removed. The escape tests now keep stray files in their own temporary folder (one had left `escaped.txt` in the user's Temp).

- How line breakers read characters, researched before building (`docs/research/UNICODE.md`): ICU4C, ICU4X and Blink each read one class derived ahead of time a character, never several properties; nobody publishes the cost. So the builder takes any value a code point, and the line breaker gets its own trie of classes later, measured against four reads.
- The trie (`tools/code_point_trie.py`): UCPTrie's fast BMP layout, but above the BMP one stage of 4096-code-point chunks instead of UCPTrie's three, for simplicity. Random runs of up to 100 over the whole range overflow its 16-bit offsets (805376 values of data), which real properties never come near; the test keeps them below U+4000.
- A planted bug the first C++ test data missed: the ASCII shortcut widened to U+00FF still passed, because the blocks after ASCII happened to be stored in code point order. The test file now repeats a block (U+00C0 as U+0080) so the order breaks, and the bug is caught.
- Tests read data files by their path from the repo, `OCELOT_SOURCE_DIR` given by CMake (the user's pick over running from the repo root or the generator writing its own expected values, which would check itself).
- The real tables came out at 81346 bytes for the four, about twice ICU4X's, against the plan's 5 to 20 KB a property (taken from ICU4X, whose small layout reads four arrays in most of the BMP). Measured by a prototype: ICU's compaction (a block found at any offset, overlapping the end) saves 13%, blocks of 16 above the BMP 12% more. The user's pick: the compaction only, as it leaves the lookup unchanged; 70814 bytes.
- The four tables (`src/unicode/`) are checked at every code point against the UCD files, read again by the tests' own reader (`tests/unicode_checks.h`). Planted bugs: the generator ignoring `LineBreak.txt`'s @missing line (755534 code points wrong) and taking Emoji lines as Extended_Pictographic (43 wrong, from `#`) were caught; a first plant matching property names by prefix changed nothing, since no other property starts the same, and was replaced. `#` joined the spot checks, which had missed it.
- The generator writes `nameOf(value)` too: the test framework cannot print an enum, so a failed check said "(no printable form)"; now it says "CM" != "XX".

### `roadmap-check` (Nov 26, 2026)

- On `unicode-data`, substep 2 was split into 2a and 2b and substep 3 into 3a and 3b only in chat, and the 3a commit changed code without touching `ROADMAP.md`; the user found the pieces missing. Rule 2 already said new work goes on the roadmap first, but nothing checked it.
- Now the `commands` hook blocks a commit on a feature branch that changes code but not `ROADMAP.md`, and rule 2 names a step split midway. The hook cannot see a split announced only in chat; the rule covers that moment. 4 tests; a planted bug (the roadmap's own change ignored) was caught.

### `truetype` (Nov 26, 2026)

- Researched first (`docs/research/FONTS.md`): every shipped engine but Ladybird reads fonts through a library, and Ladybird dropped its own in 2024; the design worth taking is read-fonts' (bounds-checked views read on demand). All 166 faces on this Windows machine use `glyf` outlines, none CFF; Latin kerning in Segoe UI and Arial is one GPOS pair lookup. The user's picks: DirectWrite lists system fonts (only to find files), fontTools dumps are the tests' answers.
- fontTools reaches the build as its pure-Python wheel fetched by PyPI's checksum (the user's pick over the machine's own install, which `-I` hides and whose version drifts). Ahem is pinned by WPT commit, as WPT makes no releases. 9 dump tests and 2 new fetch tests; 11 of 11 plants caught.
- Substep 2, opening a font: bounds checked the read-fonts way (the user's pick over checking each read): `base::ByteView` slices each structure to its size, the one check bad input can fail, and a read past a slice throws as our bug. A planted unchecked `head` read showed it: the never-throws test failed with "reading 4 bytes at 12 of a 10-byte view", not a stray read.
- The directory must be sorted with no tag twice, as the spec asks: measured first, all 166 Windows faces and DejaVu are. DejaVu's OS/2 is version 1 (86 bytes), which the first test wrongly assumed had `sxHeight`; the test now follows the dump. 30 tests; 25 of 25 plants caught. The dumps moved beside the fonts in `build/third_party/font_dumps`, so tests read them by path as the UCD.
- Substep 3, cmap: each subtable checked whole once (the user's pick over checking along each lookup). Measured first: all 279 format 4 and 56 format 12 subtables on Windows and in the test fonts keep every rule, their `length` fields included, so each is bounded by its own length. Every code point of all six format 4 and 12 subtables in the test fonts matches fontTools; 4.5 million lookups take 0.13 s in release.
- 29 plants, 26 caught at first. The dump's sort guarded nothing (fontTools reads characters in code order, and the C++ reader does not care), so it went. Format 12's start check is also covered by the glyph range check (a wrapped subtraction lands past `numGlyphs`): kept, as it does not lean on the wrap, and said in a comment. A 32-bit wrap of the start glyph was missed because the test's one wrapped case gave glyph 0, which looks missing anyway; U+10FFFF, wrapping to glyph 1, now catches it.
- Substep 4, glyphs: each checked when read, not the whole `glyf` (rule 15). Measured first over 1.45 million glyphs on Windows: at most 27 components, 4 deep, 1610 points; 310991 components placed by matching points, none scaled; `loca` and `hmtx` whole in all 168 faces. fontTools' composite drawing cannot match points, so the dump draws its flattened points with its simple-glyph code; every DejaVu Sans glyph matched on the first run.
- The planned depth limit went: each level of nesting is a component, so 64 components bound it too, and a glyph naming itself ends there. The builder padded glyphs to 4 bytes, which would have filled cut-short glyphs with zeros; only short `loca` pads now. F2DOT14 holds under 2, so the tests scale by 1.5. 42 plants, 40 caught after three test gaps were closed (equal contour ends, which a repeat flag masked first; `hmtx` short of its bearings alone; a glyph past the end, masked by full tables); two showed redundant checks, one removed, `loca`'s order kept and explained.
- Substep 5, kerning, split in five (dump, lists, pairs, a run, `kern`; the run split from the pairs midway, to keep each piece small); the user's picks: each structure checked whole once, a broken lookup dropped alone. Measured first from raw bytes, since fontTools sorts what it reads: all 520 Coverage and 738 ClassDef tables in Windows' kern lookups keep the spec's order, and `kern` is never a required feature. The dump first assumed tags of four letters; `lao ` ends in a space, so it is quoted. Lists: 31 plants, 29 caught at first. GDEF's null-offset check gives what its header would read as anyway, kept and explained; a Script cut short was masked, as the builder puts the ScriptList first and a cut breaks the later lists, so a record now points at the table's end. Kerning's research moved to `KERNING.md`, `FONTS.md` being at its budget. Pairs: all 9 tests passed at first and 10 of 10 plants were caught; a PairSet count unlike the Coverage's, which HarfBuzz reads leniently, is refused, being checked whole. A run: mark filtering sets and attachment classes read now, not later (the user's pick, two small GDEF parts), so `glyph_classes` became `glyph_definitions`; results added into the caller's span (the user's pick). 21 of 21 plants caught; two thought of were no bugs (moving on to the second glyph after no match equals moving one, skipped glyphs being skipped again). `text.md` neared its budget, so kerning got its own architecture file.
