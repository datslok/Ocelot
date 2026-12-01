# Ocelot

A web browser written from scratch in C++23, the JavaScript engine included; what it is and why: `README.md`. Same workflow as `E:\Code\GameEngine`.

Current phase and work order: `ROADMAP.md`. Research and the plan: `docs/research/BROWSER_PLAN.md`.

## Build and test

From PowerShell, prefix build commands with `$env:PATH = "C:\msys64\ucrt64\bin;C:\msys64\usr\bin;" + $env:PATH;` (MSYS2 is not on the permanent `PATH`). Run from the repo root.

**Builds, tests and plant loops run below normal priority,** so the user's calls and games keep the CPU: from PowerShell, also prefix `(Get-Process -Id $PID).PriorityClass = "BelowNormal";` (children inherit it; `visible_tests.ps1` sets it itself). Benchmarks run at normal priority, and only when the user says the PC is free.

| Command | Does |
|---|---|
| `cmake --preset debug` / `cmake --preset release` | Once after cloning: configures `build/debug` / `build/release` (`CMakePresets.json`) |
| `ninja -C build/debug` / `ninja -C build/release` | Debug build / `-O2` build of `ocelot.exe` |
| `ninja -C build/debug run` | Build and run |
| `powershell -File tools/visible_tests.ps1` | The routine suite, release, in a window the user sees (`-Build debug`, `-Arguments --times`) |
| `ocelot.exe --headless <file or url> --dump dom\|layout\|png <out>` | A page without a window: its DOM, layout tree or picture |
| `ninja -C build/release test262` (also `wpt`, `reftest-save`) | Slow suites and saving references: only when the user asks (the hook asks first) |

**When the user checks something by eye,** give each command whole, run from the repo root: `build\release\ocelot.exe view-source:docs/research/SCROLLING.md`, never a bare `ocelot.exe`.

(Built so far: the presets, the builds, `run`, `visible_tests.ps1` and `tools/docs_check.py`; `--headless --dump dom|layout|png`, the slow suites with what they test.)

## Hard rules

1. **IMPORTANT: close every browser copy you start, in the same step** (`--send quit`, then `Get-Process ocelot`). Never end a turn with one running; never touch the user's copy. How: `drive-browser` skill.
2. **IMPORTANT: research before building anything new:** how shipped browsers (Chromium, Firefox, WebKit, Ladybird, Servo) and the specs do it, with sources and numbers, saved in `docs/research/` when substantial; explain the plan; build after the user's go. New work goes on `ROADMAP.md` before any code, a step split into pieces midway too: its pieces go under it first.
3. **Tests first, and each seen to fail:** plant a bug in the code it guards, watch the test catch it, undo the bug. Plants: one per distinct behaviour, on the layer's own test program, with a timeout; estimate a run over a minute (count × time) first. Run the suite only before committing finished work. While iterating, build debug and release. Never `-DNDEBUG` or `-ffast-math`.
4. **Follow the spec to the letter:** spec algorithms are written in its order, its step numbers and section links in comments. Where we differ from the spec, say why in a comment.
5. **CMake files only list:** targets, their files and their dependencies, one `CMakeLists.txt` per folder, files named one per line. Any logic (generating code, fetching) is a Python script in `tools/` that CMake calls.
6. **Layers:** a `src/` folder includes only from lower layers (`docs/LAYOUT.md`). Includes from the `src` root with the folder, never `../`.
7. **Headless below `platform/`:** the engine never includes SDL, the GPU or OS headers, so tests and `--headless` run it without a window.
8. **Windows now, Linux later (no macOS):** OS headers (`<windows.h>`, POSIX) only in `platform/`, behind interfaces the rest uses. No compiler-only extensions. Only the JIT may assume x86-64.
9. **The engine never trusts a page.** Bytes from the network are untrusted: check every length and index, no unchecked casts. Page code reaches the network, storage and screen only through interfaces shaped as messages (no shared pointers across them), so they can move into separate processes.
10. **Deterministic for tests:** the engine reads time only through its clock interface (timers, animations, `Date.now()`), never the OS clock, and never iterates containers ordered by address. The same page and clock give the same pixels.
11. **Settings and commands:** every tunable lives in its system's settings struct, named once in its `visit()`. Actions that are not values get a command, tested through `CommandRegistry::execute`.
12. **No duplication:** search before writing; merge near-copies into one function; each tuning value in one named place. Exception: speed (keep the fast form, say why in a comment).
13. **Not by hand:** TLS and cryptography (a portable TLS library, certificates checked against the OS's store), complex-script shaping (HarfBuzz, after our Latin shaping), media codecs, WebP and AVIF. Anything else from a library needs the user's go.
14. **Branches:** one per feature, descriptive commits. Merge into `main` with `--no-ff`, push, delete the branch locally and on GitHub. Commits are authored by the user only.
15. **Build for scale and performance, not ease:** pick the design whose cost grows with what is seen or changed (dirty style, dirty layout, damaged pixels, a URL's tokens), not with the page or list size. Each plan says what its cost grows with and its RAM and CPU cost, idle and in the background too (`docs/research/LIGHTWEIGHT.md`); stage hard work so each step stays testable.
16. **IMPORTANT: two failed tries, then stop and consult the user:** say what failed and why it might, and suggest research or another approach. Never a third blind attempt.

## Conventions

- Line endings: LF everywhere, enforced by `.gitattributes`.
- Strings: UTF-8 in `std::string` at the edges; the DOM and JS keep what their specs say (JS strings are UTF-16 code units).
- **Readable by a human first:** short and concise, plain over clever. Small functions doing one thing, early returns instead of deep nesting, one idea per file. Fast code that has to be clever says why in a comment.
- **Names say what things are,** spelled out (`lineHeight`, not `lh`); spec terms keep the spec's names.
- **Comments say why, never what:** one or two lines above a function when its name does not already say it; spec step numbers as rule 4.
- **The one true brace style (1TBS):** every opening brace on the same line, functions and classes too; `} else {` on one line; braces on every branch, even one line. 4 spaces, 120 columns. `.clang-format` is the authority and a hook formats each edited file.
- Structs are filled with designated initializers (`.width = 4`), never by position.
- RAII; exceptions for programmer errors; parse errors in page content are recovered from as the spec says, never thrown out of the parser.
- Match the code around you.

## Docs

- **Where each fact goes, how docs are written, budgets:** `.claude/rules/docs.md` (loads when editing any `.md`).
- `ROADMAP.md` is the truth for unbuilt work: a step split into substeps lists them under it, indented. Each step's commit ticks or rewrites its line.
- **Never lose meaning:** over budget, move facts to their home or split the file; never trim meaning away (`compact-docs` skill).
- End of a phase: `docs-review` skill.
- "New session" or a session's end: `new-session` skill.
- **A rule, not a memory:** before saving a memory, ask whether it could be a rule instead (CLAUDE.md, a rule in `.claude/rules/`, a skill, or a hook if a script can check it). If so, write it there. Memory keeps only dated reminders and private facts that can't go in the public repo.
