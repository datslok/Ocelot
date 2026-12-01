# Build

Covers: `CMakeLists.txt`, `CMakePresets.json`, `.clang-format`, `third_party/`, `tools/fetch.py`, `tools/fetch_sdl.py`, `tools/fetch_ucd.py`, `tools/fetch_fonttools.py`, `tools/fetch_fonts.py`, `tools/fetch_break_machines.py`, `tools/fetch_harfbuzz.py`, `tools/test_fetch.py`

How the code becomes `ocelot.exe` and `tests.exe`. Commands: CLAUDE.md, "Build and test". Why CMake and Ninja over a makefile or Meson: `docs/BUILDLOG.md`, Planning.

## Tools

GCC from MSYS2's UCRT64 environment (`C:\msys64\ucrt64\bin`; `gcc` for others' C code, `g++` for ours), CMake, Ninja, and Python to fetch others' code. CMake reads the `CMakeLists.txt` files once, at configure time, and writes Ninja's build files; Ninja then rebuilds only what changed.

## Presets

`CMakePresets.json` names two builds, each in its own folder:

| Preset | Folder | Flags | For |
|---|---|---|---|
| `debug` | `build/debug` | `-O0 -g` | The debugger, iterating |
| `release` | `build/release` | `-O2 -g` | Using, measuring, the routine test suite |

- **Both set their flags themselves:** CMake's own Release flags add `-DNDEBUG`, which would switch off `assert` and break rule 3. `-ffast-math` is never used either.
- **C flags as well:** the same `-O0 -g` and `-O2 -g` for others' C code (SDL), so `-DNDEBUG` reaches none of it.
- **SDL's options:** built static (`SDL_STATIC`, no DLL), video and render only; audio, GPU, joystick, haptic, HIDAPI, sensor, camera, power, dialog, tray and Vulkan off, so none of their code or idle wake-ups come along (`docs/research/WINDOW.md`).
- **`compile_commands.json`** is written into each build folder, so the editor knows every file's flags (its error squiggles).

## The root `CMakeLists.txt`

- **C++23 with no GNU extensions** (`CMAKE_CXX_EXTENSIONS OFF`), so the code stays portable (rule 8).
- **No C++20 module scanning** (`CMAKE_CXX_SCAN_FOR_MODULES OFF`): CMake 4 otherwise adds a scan step per file, for modules we do not use.
- **Warnings:** `-Wall -Wextra`.
- **Short file names in messages:** `-fmacro-prefix-map` makes `__FILE__` relative to the repo (`tests/utf8_test.cpp`, not the full path), so test failures are short and clickable.
- **Includes from `src/`:** `#include "base/utf8.h"` from any folder (rule 6).
- **Programs at the top of the build folder:** `build/release/ocelot.exe`, `build/release/tests.exe`.

Each folder has its own `CMakeLists.txt` that only lists its target, its files one per line and its dependencies (rule 5): `src/base/`, `src/core/`, `src/encoding/`, `src/unicode/`, `src/text/`, `src/compression/`, `src/image/`, `src/dom/`, `src/html/`, `src/css/`, `src/layout/`, `src/paint/`, `src/platform/` and `src/app/` are the static libraries `base`, `core`, `encoding`, `unicode`, `text`, `compression`, `image`, `dom`, `html`, `css`, `layout`, `paint`, `platform` (which links Windows' `advapi32` for the pipe's security) and `app`; `src/app/` also makes the program `ocelot`, `tests/` the program `tests`, which links them all, and `dom_tests`, `html_tests`, `css_tests`, `layout_tests` and `paint_tests`, one layer's tests each (`docs/architecture/testing.md`), and `benchmarks/` the programs `glyph_benchmark` with its target `bench-glyphs` (`docs/architecture/rasterizer.md`, "Speed") `line_break_benchmark` with `bench-line-breaks` (`docs/architecture/unicode.md`, "Speed") and `shaping_benchmark` with `bench-shaping`, which also links HarfBuzz (`docs/architecture/shaping.md`, "Speed"), sharing `benchmarks/median_seconds.h`. `src/unicode/` and `tests/` also call `tools/generate_unicode.py` at build time for the Unicode tables, and `src/unicode/` `tools/generate_break_machine.py` for the line breaking machine (`docs/architecture/unicode.md`), and `tests/` calls `tools/dump_font.py` for the font dumps (`docs/architecture/text.md`), the logic in Python as rule 5 asks.

## `third_party/`: others' code

Others' code and data come from pinned releases, not from MSYS2, so every machine and Linux later build the same versions:

| Release | Script | Lands in | Checksum from | Why |
|---|---|---|---|---|
| SDL 3.4.20 (`.tar.gz`) | `tools/fetch_sdl.py` | `build/third_party/SDL` | GitHub's, for the release asset | `docs/research/WINDOW.md`, "Getting SDL3" |
| The Unicode Character Database 18.0.0 (`UCD.zip`, data only) | `tools/fetch_ucd.py` | `build/third_party/UCD` | Our first download: Unicode publishes none; its size matched a separate download and its ReadMe says "final data files" | `docs/research/UNICODE.md` |
| fontTools 4.69.1 (the pure-Python `.whl`, a zip), for the font tests only | `tools/fetch_fonttools.py` | `build/third_party/fonttools` | PyPI's, for the wheel | `docs/research/FONTS.md`; `docs/architecture/text.md` |
| Ahem (WPT at a pinned commit, one `.ttf`) and DejaVu Sans 2.37 (`.zip`), test fonts | `tools/fetch_fonts.py` | `build/third_party/fonts/<font>` | Our first download: neither publishes one; each size matched the source's listing | `docs/research/FONTS.md`, "Fonts to test with" |
| Unicode's line-breaking state machine, PRI #555's 18.0 draft (three `.txt`, data only) | `tools/fetch_break_machines.py` | `build/third_party/break_machines/<file>` | Our first download, identical to ICU4X's copies; a draft that changes fails it | `docs/research/LINE_BREAKING.md` |
| HarfBuzz 15.2.0 (`.tar.xz`), the shaping tests' oracle only | `tools/fetch_harfbuzz.py` | `build/third_party/harfbuzz` | GitHub's, for the release asset | `docs/research/SHAPING.md`; `docs/architecture/shaping.md` |
| The Encoding spec's `encodings.json` and `indexes.json` at a pinned commit (data only) | `tools/fetch_encoding.py` | `build/third_party/encoding/<file stem>` | Our first download; its `indexes.json` matched the spec site's | `docs/research/ENCODING.md`; `docs/architecture/encoding.md` |
| html5lib-tests at a pinned commit (`.tar.gz`, data only), the HTML parser's shared tests | `tools/fetch_html5lib_tests.py` | `build/third_party/html5lib-tests` | Our first download: GitHub publishes none for its archives | `docs/research/ENCODING.md`, "Tests"; `docs/architecture/html.md` |
| css-parsing-tests at a pinned commit of CourtBouillon's (`.tar.gz`, data only), the CSS parser's shared tests | `tools/fetch_css_parsing_tests.py` | `build/third_party/css-parsing-tests` | Our first download: GitHub publishes none for its archives | `docs/research/CSS_SYNTAX.md`, "The tests"; `docs/architecture/css.md` |
| web-platform-tests' tree construction tests at a pinned commit (62 `.dat` files, data only) | `tools/fetch_wpt_tree_tests.py` | `build/third_party/wpt-tree-tests` | Our first download: GitHub publishes none | `docs/research/TREE_BUILDER.md`, "The tests" |
| The HTML spec's `entities.json` at a pinned commit of whatwg/html-build (data only) | `tools/fetch_entities.py` | `build/third_party/entities` | Our first download, which matched the spec site's byte for byte | `docs/research/HTML_TOKENIZER.md`; `docs/architecture/html.md` |

- **Fetched at configure time:** `third_party/CMakeLists.txt` runs each script, shared by every build folder. A script holds only its version, checksum and URL (a list of `fetch.Download`s one of each a file, each in a folder of its own: `fetch_fonts.py`, `fetch_break_machines.py`, `fetch_encoding.py`, through `fetch.fetch_all`); `tools/fetch.py` does the rest, copying a download that is no archive as it is (`unpack_file`). A wrong checksum stops the configure.
- **Untrusted until checked:** an archive is unpacked only after its checksum passes. A tar (`.gz` or `.xz`, read from the file) through Python's `data` filter, which refuses names leaving the folder, links out of it and device files; a `.zip` only if no name is absolute, holds `..` or a drive (`is_safe_member`). Backslashes need no care: Python's `zipfile` turns them into slashes when it reads a zip on Windows.
- **A stamp, written last** (`ocelot-version.txt`), says the unpacking finished: a later configure with the same version does nothing, and one that died half-way starts again. Unpacked straight into place, not renamed there: Windows refuses to rename a folder while its virus scanner reads the new files.
- **Added before our flags:** the root file adds `third_party/` before `-Wall -Wextra` and the `src` include folder, and as `SYSTEM`, so neither our warnings nor its own reach our build. `EXCLUDE_FROM_ALL` builds only what we link: `platform` links `SDL3::SDL3-static`. HarfBuzz has no build of ours to run: `third_party/CMakeLists.txt` lists its one-file source `build/third_party/harfbuzz/src/harfbuzz.cc` as the static library `harfbuzz`, which only `tests` links.
- **Cost:** a fresh configure downloads 44 MB (HarfBuzz 20.8 MB, most of it its own tests, SDL 15.7 MB, the UCD 5.4 MB, fontTools 1.3 MB, the fonts 0.4 MB), runs SDL's system checks and builds SDL once; HarfBuzz's one file builds with the tests, 23 s at `-O0`; nothing after (times: `docs/BUILDLOG.md`, `window`).

## `src/app/`

The top layer (`docs/LAYOUT.md`): `main`, the launch options and the browser's settings tree, described with the commands they drive (`docs/architecture/settings-and-commands.md`). It is a library, `app`, which `tests` links too, and the program `ocelot` around `main.cpp`. The target `run` (`ninja -C build/release run`) builds `ocelot` and starts it from the repo root, where `settings.cfg` lives.

## Code style

`.clang-format` holds the style CLAUDE.md's conventions describe: the one true brace style (`BreakBeforeBraces: Attach`), braces on every branch (`InsertBraces`), 4 spaces, 120 columns, no short ifs or loops on one line, `template <typename T>` on a line of its own, `Type& name`, adjacent string literals kept on one line (`"\xE2\x82" "a"` is split so the `a` is not read into the hex escape). A hook formats each C++ file Claude edits (`docs/architecture/hooks.md`); the format check catches the rest (`docs/architecture/format-check.md`).

**Long texts across lines** (expected replies in tests) are joined with `+` (`std::string("a\n") + "b\n"`), not as a run of adjacent literals: with adjacent literals kept on one line, clang-format chops a long run inside a call into fragments (`"window." "tabs "`) and does not settle on one layout.
