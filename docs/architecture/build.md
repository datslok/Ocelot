# Build

Covers: `CMakeLists.txt`, `CMakePresets.json`, `.clang-format`

How the code becomes `ocelot.exe` and `tests.exe`. Commands: CLAUDE.md, "Build and test". Why CMake and Ninja over a makefile or Meson: `docs/BUILDLOG.md`, Planning.

## Tools

GCC from MSYS2's UCRT64 environment (`C:\msys64\ucrt64\bin`), CMake and Ninja. CMake reads the `CMakeLists.txt` files once, at configure time, and writes Ninja's build files; Ninja then rebuilds only what changed.

## Presets

`CMakePresets.json` names two builds, each in its own folder:

| Preset | Folder | Flags | For |
|---|---|---|---|
| `debug` | `build/debug` | `-O0 -g` | The debugger, iterating |
| `release` | `build/release` | `-O2 -g` | Using, measuring, the routine test suite |

- **Both set their flags themselves:** CMake's own Release flags add `-DNDEBUG`, which would switch off `assert` and break rule 3. `-ffast-math` is never used either.
- **`compile_commands.json`** is written into each build folder, so the editor knows every file's flags (its error squiggles).

## The root `CMakeLists.txt`

- **C++23 with no GNU extensions** (`CMAKE_CXX_EXTENSIONS OFF`), so the code stays portable (rule 8).
- **No C++20 module scanning** (`CMAKE_CXX_SCAN_FOR_MODULES OFF`): CMake 4 otherwise adds a scan step per file, for modules we do not use.
- **Warnings:** `-Wall -Wextra`.
- **Short file names in messages:** `-fmacro-prefix-map` makes `__FILE__` relative to the repo (`tests/utf8_test.cpp`, not the full path), so test failures are short and clickable.
- **Includes from `src/`:** `#include "base/utf8.h"` from any folder (rule 6).
- **Programs at the top of the build folder:** `build/release/ocelot.exe`, `build/release/tests.exe`.

Each folder has its own `CMakeLists.txt` that only lists its target, its files one per line and its dependencies (rule 5): `src/base/`, `src/core/`, `src/platform/` and `src/app/` are the static libraries `base`, `core`, `platform` (which links Windows' `advapi32` for the pipe's security) and `app`; `src/app/` also makes the program `ocelot`, and `tests/` the program `tests`, which links all four.

## `src/app/`

The top layer (`docs/LAYOUT.md`): `main`, the launch options and the browser's settings tree, described with the commands they drive (`docs/architecture/settings-and-commands.md`). It is a library, `app`, which `tests` links too, and the program `ocelot` around `main.cpp`.

## Code style

`.clang-format` holds the style CLAUDE.md's conventions describe: the one true brace style (`BreakBeforeBraces: Attach`), braces on every branch (`InsertBraces`), 4 spaces, 120 columns, no short ifs or loops on one line, `template <typename T>` on a line of its own, `Type& name`, adjacent string literals kept on one line (`"\xE2\x82" "a"` is split so the `a` is not read into the hex escape). A hook formats each C++ file Claude edits (`docs/architecture/hooks.md`); the format check catches the rest (`docs/architecture/format-check.md`).

**Long texts across lines** (expected replies in tests) are joined with `+` (`std::string("a\n") + "b\n"`), not as a run of adjacent literals: with adjacent literals kept on one line, clang-format chops a long run inside a call into fragments (`"window." "tabs "`) and does not settle on one layout.
