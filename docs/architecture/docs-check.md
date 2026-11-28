# The docs check

Covers: `tools/docs_check.py`, `tools/test_docs_check.py`

A Python script that keeps the docs true and small, so the rules in `.claude/rules/docs.md` are checked rather than remembered. Python rather than C++ in the test program (GameEngine's way): a docs-only change needs no build, so hooks and CI can run it on every commit.

| Command | Does |
|---|---|
| `python -I tools/docs_check.py` | Every check; prints each problem as `docs: file:line: what`; exit code 1 on any |
| `python -I tools/docs_check.py --report` | Warnings for the end-of-phase docs review; never fails |
| `python -I tools/test_docs_check.py` | The check's own tests; `visible_tests.ps1` runs them too |

Every limit is a named constant at the top of the script.

## The checks

| Check | Fails when |
|---|---|
| Budgets | Root `CLAUDE.md` past 8 KB; a folder `CLAUDE.md`, rule or skill past 4 KB; `README.md`, an architecture or research file past 20 KB; the build log's index or a part of it (`docs/buildlog/`) past 30 KB |
| Rule lines | A prose line past 400 characters in a file Claude reads as rules (`CLAUDE.md` files, rules, skills); tables and code blocks exempt |
| Roadmap steps | A `ROADMAP.md` step or substep past 120 characters of prose; code spans and link targets do not count |
| Paths | A path in backticks in a current doc does not exist (below) |
| Index | A doc under `docs/` is missing from `docs/INDEX.md` |
| Coverage | A code file in `src/`, `tests/`, `tools/`, `benchmarks/` or `third_party/` is on no architecture file's `Covers:` line |
| Layers | A quoted `#include` in `src/` comes from a higher layer or another folder of the same layer of `docs/LAYOUT.md`, uses `../`, or has no folder; or a `src/` folder is not in the table |
| OS headers | An angle-bracket `#include` of an OS, SDL or GPU header (`<windows.h>`, `<unistd.h>`, `<sys/...>`, `<SDL3/...>`, `<vulkan/...>`, Direct3D; any case) in `src/` outside `platform/`; the list is `OS_HEADER`, and standard headers pass |
| OS clock | A line in `src/` outside `platform/` and the clock's own files (`CLOCK_FILES`) reads the OS's time: `steady_clock`, `system_clock`, `high_resolution_clock`, `time()`, `clock()`, `GetTickCount`, `QueryPerformanceCounter`, `GetSystemTime...` and POSIX's (`OS_CLOCK`); a line comment, and a name only containing such a word (`runtime()`, `timer.clock()`), pass. Rule 10 |
| README | `README.md` leaves out a launch option, or names a setting key that does not exist (below) |
| Repeats | Twelve identical words in a row in two current docs (one fact with two homes) |

**Current docs** are the ones saying how things are now: `CLAUDE.md` files, rules, skills, `README.md`, `docs/INDEX.md`, `docs/LAYOUT.md` and architecture files. The roadmap, build log and research name what is planned or gone, so paths, repeats and the report skip them. Fenced code blocks are skipped everywhere: they hold examples, not claims.

## What counts as a path

A code span is a path when it names a repo file or folder: it has a `/`, or it is a bare name ending in `.md`, `.h`, `.cpp`, `.py` or `.ps1`. Not paths: placeholders (`<name>`), wildcards, commands (spaces, leading `-`), Windows paths, home folders (`~/`), links and build outputs under `build/`.

- **Found** from the repo root, `src/` or the doc's own folder, with or without `.h` or `.cpp` (a module by its stem: `base/utf8`); a bare name anywhere in the repo.
- **Planned folders:** a folder in `docs/LAYOUT.md`'s table may be named before it exists (`platform/`), as the layout is the plan for `src/`; a file inside it may not.

## Repeats

Shingling (Broder 1997, how search engines spot copied pages): each run of twelve lowercase words, punctuation and line breaks ignored, is a dictionary key. A run already seen in another doc is a repeat. The cost grows with the words read, not with pairs of docs. A repeat within one doc passes; each pair of docs is named once.

## The README against the program

The check keeps no list of its own: it reads the program's.

- **Launch options** come from `src/app/launch_options.cpp`, the `"Options: ..."` text printed for a wrong option. Each must appear in a code span of `README.md` as a whole word (`--send-all` does not name `--send`); prose does not count.
- **Setting keys** come from the test that keeps every key as it is (`theBrowserSettingsKeysAreKept` in `tests/browser_settings_test.cpp`): the dotted names before each `=`. A dotted name in a README code span whose first word is a settings group (`window`, `commands`, `appearance`) must be one of them; `settings.cfg` or `docs/INDEX.md` are not keys.
- **Names only:** whether the README describes them well is left to the docs review. Without the program's files (another repo's docs) there is nothing to compare, and nothing is named.

## The report

`--report` warns, in current docs, of:

- **Dates** (`2026-11-25`, `Nov 25`): history goes in the build log or roadmap.
- **Timings** (`16 ms`, `60 fps`): if measured, the build log; a budget may stay.
- **Names the code no longer has:** a code span that looks like code (a capital past its first letter, an underscore, `::` or a call) whose parts are not names in `src/`, `tests/`, `tools/`, `benchmarks/`, `third_party/` or the root build files. A part of an underscored name counts (`RUN_WORDS`). Hex numbers in capitals (`BF`) are not names. Warned once per span in a doc. A rule may name what a later branch builds, which is why these are warnings.

## Tests

`tools/test_docs_check.py` (`unittest`): each test builds a small repo in a temporary folder and checks one rule, for both a problem and a pass. Planted bugs in the checks run the tests with `-B` after deleting Python's `__pycache__` folder in `tools/`: a plant of the same size written in the same second looks unchanged to Python's bytecode cache.
