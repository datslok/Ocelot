# The format check

Covers: `tools/format_check.py`, `tools/test_format_check.py`

A Python script that fails when a C++ file of ours does not match `.clang-format`. The hook formats each file Claude writes (`docs/architecture/hooks.md`); this check catches files edited by hand, and `visible_tests.ps1` runs it with the suite.

| Command | Does |
|---|---|
| `python -I tools/format_check.py` | Prints each unformatted file as `format: path: does not match .clang-format`; exit code 1 on any |
| `python -I tools/test_format_check.py` | Its tests, also run by the suite |

## Which files

**Ours to format:** every `.h` and `.cpp` inside the project, outside `build/` and the external folder kept for others' code (BoringSSL, later). `wants_format` decides it, for this check and for the hook alike. The walk never enters `build/`, the external folder or `.git/`, so build output costs nothing.

**clang-format** comes from `PATH`, else from MSYS2's `C:\msys64\ucrt64\bin` (`clang_format`, shared with the hook). Not finding it is a problem, never a pass.

## How it runs

- **In batches:** `clang-format --dry-run --Werror` over 200 files a run, from the repo root, so its complaints name repo paths. One run for all files would be fastest, but a Windows command line holds 32767 characters. Its cost grows with the C++ files, and only while the suite runs.
- **One problem per file,** however many lines are off, in path order.
- **Its complaints are read as UTF-8,** as clang-format writes them, quoting the lines it would change: in Windows' codepage some bytes of Thai or Hindi have no character and stopped the check.
- **A failure naming no file** (a bad `.clang-format`, a crash) is a problem with clang-format's own message, so a broken run never passes.

## Tests

`tools/test_format_check.py`, as the docs check's tests are built (`docs/architecture/docs-check.md`), its small repos holding the project's `.clang-format`. They cover formatted and unformatted files, skipped folders, a file past the first batch, clang-format missing or failing, and a complaint quoting text beyond Latin.
