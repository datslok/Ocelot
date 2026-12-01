# `--dump png` and reference pages

A page as a picture without a window, and page tests checked by the suite, phase 3 (`ROADMAP.md`, step 6). How WPT and the engines compare a page with its reference, what "fuzzy" means, and the plan. Sources read Dec 1, 2026; **[unverified]** marks what was not checked in code.

## WPT's reftests

- **A test names its references** ([reftests](https://web-platform-tests.org/writing-tests/reftests.html)): `<link rel=match href>` or `rel=mismatch`, the rel exactly and the href stripped and resolved against the test (`tools/manifest/sourcefile.py`, `SourceFile.references`). The docs: "If there are any match references, at least one must match, and if there are any mismatch references, all must mismatch." wptrunner's code differs: `run_test` walks the references and their own (a chain) depth-first and passes at the first one whose relation holds.
- **Fuzzy:** `<meta name=fuzzy content="maxDifference=15;totalPixels=300">`, the names optional (`15;300`), both values required, inclusive ranges (`10-15;200-300`), one reference's own with its URL first (`ref.html:10-15;200-300`), one without a prefix for any other. maxDifference is the largest |test − reference| over every pixel's r, g and b; totalPixels counts the pixels differing at all.
- **The check** (`tools/wptrunner/wptrunner/executors/base.py`, `check_pass`): equal hashes pass at once; without fuzzy, or with `0-0;0-0`, both counts must be 0; else both must lie in their ranges, or none differ where the pixel range starts at 0, or no channel be off where the difference's range starts at 0.
- **The manifest's parse** (`SourceFile.fuzzy`, `parse_ref_keyed_meta`): the reference before the content's last colon, which must name one of the test's references; exactly two `;`-separated ranges, each optionally `name=` (stripped), `min-max` or one value, integers; named values first, the rest by place; its errors "Malformed fuzzy value", "is not a valid fuzzy property", "Got multiple values for argument", "must be a range of integers", "Got multiple fuzzy values for key", "doesn't correspond to a reference". `get_fuzzy` takes the most specific: the chain and relation, then the reference's URL, then the unprefixed value; the test's metadata files before the page's meta.
- **800 × 600**, the viewport's screenshot through WebDriver, scrollbars included (`executorwebdriver.py`). `class=reftest-wait` delays it until removed.
- **Machine-independent** because both pictures come from the same machine; tests not about text use Ahem (`/fonts/ahem.css`, [ahem](https://web-platform-tests.org/writing-tests/ahem.html): sizes a multiple of 5 px, 20 px or more). wptrunner runs Chrome with `NoFontAntialiasing`.

## The engines

- **Ladybird** (`Documentation/Testing.md`, `Tests/LibWeb/test-web/main.cpp`): `Ref/input/` tests with `<link rel=match href="../expected/x-ref.html">`, test and reference screenshotted in one run; on failure `.actual.png`, `.expected.png`, `.diff.png`. WPT's fuzzy meta honoured since July 2025 (`Fuzzy.cpp`: `parse_fuzzy_match`, `fuzzy_screenshot_match` over `Gfx::Bitmap::diff`). Screenshot tests keep PNGs in the repo, discouraged as fragile across platforms. Layout tests map the generic families to fixed fonts (`is_layout_test_mode`).
- **Chromium** (`docs/testing/writing_web_tests.md`): prefers JS tests, then reftests (`foo-expected.html`, `-expected-mismatch.html` or `rel=match`), then pixel tests against `-expected.png` baselines, often one a platform, called "cumbersome". 800 × 600; Ahem unless the test is about text. `<meta name=fuzzy>` honoured by `run_web_tests` **[unverified in code]**.
- **Firefox** ([Reftest](https://firefox-source-docs.mozilla.org/layout/Reftest.html)): `reftest.list` lines, `==` and `!=`, `fuzzy(minDiff-maxDiff,minCount-maxCount)` and `fuzzy-if(condition,…)`; references always pages; 800 × 1000.
- **Servo** runs WPT through wptrunner (`executorservo.py`), both screenshots in one run.
- **Command-line screenshots** take the viewport: Chrome's `--screenshot` at `--window-size`, Ladybird's `--headless=screenshot` at 800 × 600. The canvas colour covers all of it ([CSS Backgrounds 3 §2.11.2](https://www.w3.org/TR/css-backgrounds-3/#special-backgrounds)).

## What Ocelot takes

- **`--headless <file> --dump png <out>`:** the viewport, `headless.width` by `headless.height` (800 × 600), painted as the window paints it (`app::PageView`) in the system's fonts, written by `image::encodePng`.
- **Reference pages, not saved pictures**, as every engine: `tests/pages/` holds tests naming references by `rel=match` and `rel=mismatch`; the suite renders each test and its references in one run on one machine, so a Windows version's fonts cannot fail them. On failure the test's picture, the reference's and a heatmap go to `build/<preset>/reftest/`. Saved pictures (`tests/references/`) stay for the rasterizer's glyphs, where no page can be the reference.
- **WPT's fuzzy to the letter:** the meta parsed as the manifest parses it, `check_pass`'s rules, exact without one; the two counts are `test::compareImages`' largest difference and differing pixels. So WPT's own reftests can later run on the same check.
- **The docs' rule over the runner's:** one match reference matching, every mismatch one differing, as the docs state it; wptrunner's any-one-holds walk would pass a test whose mismatch reference matched.
- **Not yet:** chains (a reference's own references) until a test needs one; `reftest-wait` until scripts (phase 7); metadata files beside the meta.
- **Cost:** two layouts and paints of 800 × 600 a test, about 1.9 MB a picture while it runs; nothing in the browser itself.
