# Testing

Covers: `tests/`, `tools/visible_tests.ps1`

Our own small test framework, one program (`tests.exe`) holding every unit test, a smaller program per layer holding that layer's, and a script that runs the whole suite in a window the user can watch. Why our own and not plain `assert`: `docs/BUILDLOG.md`, phase 0.

## Writing a test

A test is a function in a `tests/<topic>_test.cpp` file, listed in `tests/CMakeLists.txt`:

```cpp
TEST(eachLengthDecodesAtItsEdges) {
    CHECK_EQUAL(decode("\xC2\x80"), std::u32string(U"\u0080"));
}
```

- **`TEST(name)`** registers the test before `main` runs; there is no list to keep in step.
- **`CHECK(condition)`, `CHECK_EQUAL(actual, expected)`** record a failure and let the test go on, so one run shows every broken check.
- **`REQUIRE`, `REQUIRE_EQUAL`** stop the test on failure, for checks later lines depend on (a size before indexing).
- **Failure messages** give the file, line, the check as written and both values. Integers of mixed signs compare by value, C strings as text, characters as `U+00E9`, code-point strings as `[U+0061 U+FFFD]` so a run of U+FFFD can be counted.
- **An exception** thrown out of a test is a failure, not a crash.
- **Data files** live in `tests/data/`. `test::readSourceFile("tests/data/x.txt")` reads one by its path from the repo root, wherever `tests.exe` was started: `tests/CMakeLists.txt` names the repo folder in `OCELOT_SOURCE_DIR`, the one value there past a plain list (rule 5). A file it cannot read fails the test. Downloaded data is read the same way, as the UCD from `build/third_party/UCD` (`docs/architecture/unicode.md`). Data made at build time from downloads lands beside them, shared by every build folder, as the font dumps `tests/CMakeLists.txt` writes into `build/third_party/font_dumps` (`docs/architecture/text.md`).
- **Pictures** (`tests/png_reader.h`, `tests/image_compare.h`): `test::readOurPng` reads back only the PNGs `image::encodePng` writes (8-bit RGB, filter 0, stored deflate blocks), every length, CRC and Adler-32 checked, anything else refused with its reason; until phase 4's PNG decoder. `test::compareImages` is GameEngine's comparison on pixel buffers: by default no channel off by more than 1 step and at most 0.1% of pixels different at all (a whole picture a step brighter is a change), and a heatmap black where equal, yellow within the tolerance, red beyond it.
- **Files a test writes** go in a `test::TempFolder` (`tests/temp_folder.h`): a folder of its own under the system's temp folder, emptied first and removed when the test ends.

Each test is written first and seen to fail, then a planted bug in the code it guards must be caught (CLAUDE.md rule 3).

## A program per layer

`tests.exe` links every library and takes most of a minute to relink; a plant loop relinks it once per planted bug. So a layer's tests also make a program of their own that links only what the layer needs, in seconds.

- **`test_framework`** (`tests/CMakeLists.txt`): `test.cpp` with `main`, the progress bar, reference pictures, `--set`'s settings and the converters' quoted strings (`quoted.h`), linking `base`, `core`, `image` and `compression`, shared by every test program. It carries `OCELOT_SOURCE_DIR` and `OCELOT_BINARY_DIR`.
- **A layer's test files** are an object library (`dom_test_files`), compiled once and linked into `tests.exe` and the layer's program both: an object library keeps every file, so each `TEST` registers, where a static library would drop files nothing calls.
- **So far:** `dom_tests.exe`, `src/dom/`'s tests (`dom.md`), `html_tests.exe`, `src/html/`'s (`html.md`, `tree-builder.md`), `css_tests.exe`, `src/css/`'s (`css.md`), `layout_tests.exe`, `src/layout/`'s (`layout.md`), and `paint_tests.exe`, `src/paint/`'s (`paint.md`); the layout and paint tests share pages laid out in Ahem through the static library `layout_test_support`, as an object library does not pass its objects on to the targets linking it. It takes the same names and options as `tests.exe` and shares `test_times.txt`, each run keeping the times of tests it did not run.
- **The suite** is still `tests.exe`, which holds every layer's tests.

## Running

| Command | Does |
|---|---|
| `build/debug/tests.exe` | Every test; exit code 1 on any failure |
| `build/release/dom_tests.exe`, `html_tests.exe`, `css_tests.exe`, `layout_tests.exe`, `paint_tests.exe` | Only the DOM's, HTML's, CSS's, layout's or paint's tests, the same options; links in seconds |
| `tests.exe utf8 progress` | Only tests whose names contain one of the words; no match is a failure (a typo, not a pass) |
| `tests.exe --times` | Afterwards, the 30 slowest tests with their share of the run |
| `tests.exe --set text.gamma=1.2 eyeText` | Tests drawing for the eye with other settings (`--set key=value`, any number, as `ocelot.exe` takes it); checking tests never read them |
| `ninja -C build/release reftest-save` | `tests.exe --save-references referenceText`: the reference pictures saved anew; the user's command only (a hook asks first) |
| `powershell -File tools/visible_tests.ps1` | Builds release and runs every test in a window titled "Ocelot tests" (`-Build debug`, `-Arguments "--times utf8"`) |

Tests run sorted by file and line, the same order every run.

## Reference pictures

`CHECK_REFERENCE(picture, name)` (`tests/reference_picture.h`) compares a picture with `tests/references/<name>.png`, committed and the same on every machine, by `compareImages`' default tolerance.

- **Missing or different:** the test fails, naming the picture saved in `build/<preset>/reftest/<name>.png` and, when the sizes match, a heatmap beside it.
- **Saving:** after looking at a new picture, `ninja -C build/release reftest-save` makes it the reference (`--save-references`, which makes every check save instead of compare), for tests named `referenceText...` only, so a new reference test takes that prefix. Only the user runs it.
- **What is pictured** (`tests/reference_text_test.cpp`): "Hamburgefonstiv 0123" in DejaVu Sans at 9, 12, 16 and 24 px, `#E8E8E8` on `#121212` and black on white, through the glyph cache and Chromium on Windows' gamma and contrast. `test::drawTextLine` (`tests/text_line.h`) shapes the line with `text::Shaper` and draws it with `text::drawGlyphRun` (`paragraph.md`); `tests/text_line_test.cpp` checks that against the same glyphs placed by hand. DejaVu kerns one pair in the line, "rg". `tests/draw_text_test.cpp`'s `paragraph`: README's first paragraph in DejaVu Sans at 16 px, filled to 300 px (6 lines), white on black.
- **For the eye, not references** (`tests/eye_text_test.cpp`): the sample sentence in Segoe UI at 12, 13, 14, 16, 20 and 24 px, light on dark and dark on light, saved as `build/<preset>/eye/segoe_ui_*.png`. Segoe UI differs between Windows versions, so nothing is compared; the test is skipped without it and found through the system font list. `tests/data/eye_text.html` shows Chrome the same words, sizes and colours, to open beside them at 100% zoom; gamma and contrast are tried with `--set`.
- **The check's own tests** (`tests/reference_picture_test.cpp`) run in a temp folder: missing, saved then matching, differing with a heatmap, a size change.

## Reference pages

`tests/pages/` holds pages that name references, as WPT's reftests (`docs/research/REFTESTS.md`): `<link rel=match href>` (should look the same) or `rel=mismatch` (should differ), a reference's name ending `-ref.html` by custom; a page naming none is only a reference. `pagesLookLikeTheirReferences` (`tests/pages_test.cpp`) renders each test and its references with `app::paintPage` at 800 × 600 in the system's fonts and compares them, so both pictures come from one machine and no font version can fail them.

- **Passing** (`test::runReftest`, `tests/reftest.h`): one match reference matching, every mismatch one differing, as WPT's docs say. Matching is exact unless the page has a `<meta name=fuzzy content="maxDifference;totalPixels">`, parsed and checked as wptrunner does (`tests/fuzzy.h`): a reference's own (`ref.html:` before the value) over the one without a prefix.
- **Failing:** the test's picture, each failing reference's and a heatmap go to `build/<preset>/reftest/pages/` (`<test>.actual.png`, `<test>.<ref>.expected.png`, `<test>.<ref>.diff.png`), and the failure names the pair, the largest difference and the pixels differing.
- **Adding one:** a test page and its reference, each the simplest markup showing the same picture another way; no new code. Chains and `reftest-wait` are not followed yet.
- **Tests of the runner** (`tests/reftest_test.cpp`, in Ahem in a temp folder) and of fuzzy (`tests/fuzzy_test.cpp`, the manifest's cases and errors, `check_pass`'s ranges and its two from-zero cases).

## The progress bar

`tests.exe` writes a line per test as it starts, so the window scrolls, the last line being the test running:

```
[########----------------------]  27%  10/36  ~1 s left  everyCodePointRoundTrips
```

- **Weighted by time, not count:** each test is expected to take as long as it did last run, from `test_times.txt` beside `tests.exe` (`0.152 everyCodePointRoundTrips`, a line per test). A test not in the file is expected to take the mean of the known ones, or 1 s with none known.
- **Time left** scales the expected rest by this run's pace so far, so a busy machine shows a later finish.
- **Saved after each run:** this run's times replace last run's; tests not run this time keep theirs, so a filtered run loses nothing. Bad lines in the file are skipped.
- **Drawn on the window itself** (`CONOUT$`), not on standard output, so the results can go to a log while the bar shows. With no window (CI) it is not drawn.
- **Logic and drawing apart:** `tests/progress.cpp` builds the lines as strings (unit tested); `ConsoleProgress` only writes them (checked by eye).

## The visible runner

`tools/visible_tests.ps1` sets its own priority to below normal, which the build, the window and the tests inherit, so a call or a game keeps the CPU. It builds `tests.exe`, then starts itself in a new window (`-InWindow`), where `tests.exe` runs with its output going to `%TEMP%\ocelot_tests.log`, then into the same log the docs check and its tests (`docs/architecture/docs-check.md`), the format check and its tests (`docs/architecture/format-check.md`), the literal check and its tests (`docs/architecture/literal-check.md`), the personal check's tests (`docs/architecture/personal-check.md`), the fetch scripts' (`docs/architecture/build.md`), the Unicode generator's (`docs/architecture/unicode.md`), the encoding generator's (`docs/architecture/encoding.md`), the tokenizer tests' converter's and the entity generator's (`docs/architecture/html.md`), the font dump's (`docs/architecture/text.md`) and the hooks' tests (`docs/architecture/hooks.md`). Any of them failing fails the run.

- **On success** the window closes as soon as the run ends.
- **On failure** the window shows the log and stays open until its close button is clicked or 60 s pass (`$failureSeconds`). No key closes it: the window takes the keyboard when it opens, and typing meant elsewhere closed it at once. Never open forever, as a run an AI started would hang.
- **The result** is written to `ocelot_tests.log.code` before the wait, since a window closed with its button reports its own exit code. The script prints the log and exits with that code; with no code file, the window was closed mid-run, and the script fails.
