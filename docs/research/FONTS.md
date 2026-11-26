# Fonts: reading TrueType and OpenType files

How shipped engines read font files, what the OpenType tables phase 1 needs hold, how font parsers get broken, where Windows keeps its fonts, which fonts to test with, and what Ocelot takes. Read on Nov 26, 2026. Marked **[inf]**: a reading of the cited source, not something it states.

## How shipped engines read fonts

| Engine | System fonts | Web fonts | Own parser |
|---|---|---|---|
| Chromium | DirectWrite on Windows, CoreText on Mac; Fontations on Linux and Android since Chrome 136 | OTS, then Fontations (Linux, Android, ChromeOS since 133; on Windows and Mac only formats the OS lacks) | Fontations (Rust); FreeType removed from Blink in Chrome 145 ([memory safety for fonts](https://developer.chrome.com/blog/memory-safety-fonts), [blink-dev](https://groups.google.com/a/chromium.org/g/blink-dev/c/4xUt73fxCrU)) |
| Firefox | DirectWrite (`gfxDWriteFontList.cpp`), Fontconfig and FreeType on Linux, CoreText on Mac | OTS (`gfxUserFontSet.cpp`); skrifa behind `gfx.font_rendering.fontations.enabled`, off, Nightly builds only | None ([gfx/thebes](https://github.com/mozilla-firefox/firefox/tree/main/gfx/thebes)) |
| WebKit | CoreText on Apple; Skia over FreeType on GTK and WPE | The same; WOFF2 by Google's `woff2`; no OTS found [inf] | None ([WebKit](https://github.com/WebKit/WebKit)) |
| Ladybird | Its own until 2024; now Skia, FreeType, HarfBuzz | The same | Deleted (below) |
| Servo | `read-fonts` and `skrifa` for tables on every OS, beside FreeType, DirectWrite (`dwrote`) or CoreText; shaping by HarfBuzz or HarfRust | The same | None ([Cargo.toml](https://github.com/servo/servo/blob/main/components/fonts/Cargo.toml)) |

- **Chrome's reasons for Fontations:** FreeType's fuzzer bugs cost "at least 0.25" of an engineer; a COLRv1 bug took over 10 months of fuzzing to surface. Skrifa, fuzzed since June 2024: 39 bugs, none security-critical, about 700 unit tests; checked against FreeType pixel by pixel ("fauntlet"). No speed numbers published.
- **OTS in Chrome** (`web_font_decoder.cc`): decompressed web fonts capped at 128 MB; CBDT, CBLC, COLR, CPAL, CFF2, sbix, STAT, GDEF, GPOS, GSUB, BASE and the variation tables pass unchecked, to "let HarfBuzz handle how to deal with broken tables" ([source](https://github.com/chromium/chromium/blob/main/third_party/blink/renderer/platform/fonts/web_font_decoder.cc)).
- **Ladybird's parser, the one hand-written by a browser:** 11 files, 3912 lines (`LibGfx/Font/OpenType/`): head, name, hhea, maxp, hmtx, cmap, loca, glyf, OS/2, kern, fpgm, prep, CBLC, CBDT, GPOS; TTC headers read, CFF refused, the start of a hinting interpreter. One walk over the table directory kept a slice per table; needed headers parsed up front, glyphs on demand. Replaced by Skia in July to September 2024 (performance first; PR [#1278](https://github.com/LadybirdBrowser/ladybird/pull/1278), −3249 lines, because it failed on the TrueType collections holding emoji on macOS); HarfBuzz shapes since August 2024.
- **How read-fonts reads** ([fontations](https://github.com/googlefonts/fontations), [codegen tour](https://github.com/googlefonts/fontations/blob/main/docs/codegen-tour.md)): "no allocation and no copying"; opening a table checks only that its fixed fields and arrays fit ("essentially just bounds checking"), "not recursive (it does not chase offsets)"; getters read bytes when called, offsets followed on access, each returning an error when out of bounds. Most of the table code is generated from table descriptions.
- **Lazy against eager:** OTS parses every table and writes a new font before use; read-fonts and HarfBuzz (`hb_table_lazy_loader_t`) read a table the first time it is asked for; FreeType reads the core tables on opening, glyphs on demand [inf]. The shipped pattern: sanitize a web font once, then read lazily [inf].

## The tables (OpenType 1.9.1)

All big-endian. Sources: the [OpenType spec](https://learn.microsoft.com/en-us/typography/opentype/spec/), Apple's [TrueType reference](https://developer.apple.com/fonts/TrueType-Reference-Manual/).

- **Table directory** ([otff](https://learn.microsoft.com/en-us/typography/opentype/spec/otff#table-directory)): `sfntVersion` (0x00010000 TrueType, `OTTO` CFF; Apple's `true` too), `numTables`, three search fields the spec says to compute, never trust ("an attack vector"), then 16-byte records `{tag, checksum, offset, length}` sorted by tag. Tables on 4-byte boundaries, may interleave; duplicate tags "unpredictable". Checksums: a bad one need not reject a font [inf].
- **Collections** (`ttcf`, [TTC header](https://learn.microsoft.com/en-us/typography/opentype/spec/otff#ttc-header)): version 1 or 2, `numFonts`, a directory offset each; offsets from the file's start; fonts share tables, so one offset appears twice.
- **head** (54 bytes): magic 0x5F0F3CF5, `unitsPerEm` 16 to 16384, `indexToLocFormat` 0 (short loca) or 1. **hhea:** `numberOfHMetrics`, ascender, descender, line gap. **maxp:** `numGlyphs` (u16); version 1.0 (32 bytes) for TrueType holds maxima, 0.5 (6 bytes) for CFF. **OS/2:** versions 0 to 5, 78 to 100 bytes [inf], so check the length before each field; `fsSelection` bit 7 (USE_TYPO_METRICS) asks for the typo metrics as line spacing. **name:** platform 3, encoding 1, UTF-16BE, IDs 1, 2, 16, 17 for the family.
- **cmap** ([cmap](https://learn.microsoft.com/en-us/typography/opentype/spec/cmap)): formats 0, 2, 4, 6, 8, 10, 12, 13, 14; "formats 4 or 12 are appropriate for most new fonts"; with both a 16-bit and a 32-bit Unicode subtable, "the 32-bit encoding should be used". Order [inf]: 3/10 (12), 0/4 and 0/6, 3/1 (4), 0/3, then 3/0 (symbol fonts, codes near U+F020). Format 14 (0/5) holds variation sequences.
  - **Format 4:** parallel arrays `endCode`, `startCode`, `idDelta`, `idRangeOffset`, `glyphIdArray`; last segment ends at 0xFFFF. With `idRangeOffset` 0 the glyph is `(c + idDelta) mod 65536`; otherwise read at `&idRangeOffset[i] + idRangeOffset[i]/2 + (c − startCode[i])`, an address relative to the entry itself, so check it against the subtable's end.
  - **Format 12:** sorted, disjoint groups `{start, end, startGlyph}` (u32); glyph `startGlyph + (c − start)`.
- **loca and glyf** ([loca](https://learn.microsoft.com/en-us/typography/opentype/spec/loca), [glyf](https://learn.microsoft.com/en-us/typography/opentype/spec/glyf)): `numGlyphs + 1` ascending offsets (short: half the offset in a u16); equal neighbours mean no outline (space). A glyph: `numberOfContours` (i16) and its box, then:
  - **Simple** (contours ≥ 0): contour end points, instructions, flags (on-curve, x-short, y-short, repeat, x-same-or-positive, y-same-or-positive, overlap), then x deltas, then y deltas; all flags decoded first to find where y starts. Quadratic curves; two off-curve points in a row imply an on-curve point midway ([TrueType fundamentals](https://learn.microsoft.com/en-us/typography/opentype/spec/ttch01)); a contour may start off-curve.
  - **Composite** (contours < 0): components `{flags, glyph, two arguments}` with a scale, x and y scales or a 2×2 matrix (F2DOT14); arguments are an offset (`ARGS_ARE_XY_VALUES`) or two points to align; `USE_MY_METRICS`; offsets unscaled by default. The graph "must be acyclic", no depth limit given.
- **hmtx** ([hmtx](https://learn.microsoft.com/en-us/typography/opentype/spec/hmtx)): `numberOfHMetrics` pairs `{advance, lsb}`, then side bearings alone; later glyphs take the last advance.
- **kern** ([Microsoft](https://learn.microsoft.com/en-us/typography/opentype/spec/kern), [Apple](https://developer.apple.com/fonts/TrueType-Reference-Manual/RM06/Chap6kern.html)): two header layouts, told apart by the first u16 (0 Microsoft, 1 Apple) [inf]. "Format 0 is the only subtable format supported by Windows": pairs `{left, right, value}` sorted by `left << 16 | right`, for binary search. The subtable length is a u16 and overflows: trust `nPairs` (measured below).
- **GPOS** ([gpos](https://learn.microsoft.com/en-us/typography/opentype/spec/gpos), [common tables](https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2)): ScriptList → LangSys → feature indices; FeatureList → lookup indices; lookups run in LookupList order, the first matching subtable wins. Kerning is feature `kern`, lookup type 2:
  - **Pair format 1:** a PairSet per covered first glyph, `{second, value1, value2}` sorted by second. **Format 2:** two ClassDefs, a `class1Count × class2Count` matrix (class 0 included).
  - **ValueFormat:** bits x-placement, y-placement, x-advance, y-advance, then device offsets; 2 bytes a set bit, in that order. Coverage formats 1 (glyph list) and 2 (ranges); ClassDef formats 1 (array) and 2 (ranges), unlisted glyphs class 0.
  - **Type 9, extension:** a 32-bit offset to a subtable of another type, for tables past 16-bit offsets.
  - **Lookup flag IgnoreMarks** (8) skips glyphs GDEF calls marks.
- **kern or GPOS:** the spec gives no rule. HarfBuzz applies `kern` only when GPOS has no `kern` feature for the script ([hb-ot-shape.cc](https://raw.githubusercontent.com/harfbuzz/harfbuzz/main/src/hb-ot-shape.cc)); Verdana and Trebuchet, GPOS without `kern` beside a `kern` table, were the case ([2010](https://lists.freedesktop.org/archives/harfbuzz/2010-July/000741.html)).
- **CFF** (`OTTO`, [cff](https://learn.microsoft.com/en-us/typography/opentype/spec/cff), Adobe TN5176 and TN5177): INDEX and DICT structures, CID fonts, subroutines, a stack machine of about 40 operators, cubic curves; 1.5 to 3 thousand lines [inf]. 9% of web fonts are CFF, 91% glyf; "nobody is using CFF2" ([Web Almanac 2022](https://almanac.httparchive.org/en/2022/fonts)).
- **Hinting:** Chromium on Linux hints slightly, and not at all with subpixel positioning ([font_render_params_linux.cc](https://chromium.googlesource.com/git/chromium/+/trunk/ui/gfx/font_render_params_linux.cc)); FreeType's light hinting snaps only vertically and "gives a much better" default than native hinting ([FreeType](https://freetype.org/freetype2/docs/hinting/text-rendering-general.html)); macOS ignores TrueType instructions [inf].
- **Variable fonts** ([overview](https://learn.microsoft.com/en-us/typography/opentype/spec/otvaroverview)): `fvar` axes, `avar` remapping, `gvar` per-point deltas with interpolation of untouched points, `HVAR` and `MVAR` for metrics. The default instance is the plain `glyf` outlines [inf]. Segoe UI Variable: weight 100 to 700, optical size 8 to 36 pt ([Windows 11 fonts](https://learn.microsoft.com/typography/fonts/windows_11_font_list)); classic Segoe UI is static.

## The fonts on this Windows 11 machine, measured

fontTools 4.68 over `C:\Windows\Fonts`: 128 `.ttf`, 15 `.ttc`, 192 bitmap `.fon`, 350 MB; 166 faces. The `HKLM` font registry key has 153 values.

| Faces | Count |
|---|---|
| TrueType outlines (`glyf`) | 166 (no CFF at all) |
| Hinted (`fpgm` or `prep`) | 162 |
| `GPOS` / `kern` / both | 148 / 92 / 91 |
| Variable (`fvar`) | 4 |
| cmap 3/1 format 4 / 3/10 format 12 / 0/5 format 14 | 162 / 53 / 19 |
| `kern` subtables longer than their u16 length says | 17 |

| Font | Glyphs | Composite | Deepest | Most points | `glyf` bytes | Latin kerning in GPOS |
|---|---|---|---|---|---|---|
| Segoe UI | 5395 | 2288 | 1 | 697 | 615656 | One pair lookup, format 1, 3990 pairs, x-advance; `kern` 8292 pairs |
| Arial | 4651 | 2030 | 2 | 693 | 690982 | One pair lookup, format 2, 158 × 158 classes; `kern` 909 pairs |
| Times New Roman | 4731 | 1881 | 2 | 693 | 838836 | As Arial; `kern` 867 pairs |
| Segoe UI Variable | 2530 | 1110 | 2 | 338 | 210544 | Format 1, 9430 pairs, x-advance with device (variation) offsets; `gvar` 1407038 bytes |

- **Latin kerning is one plain pair lookup,** flag IgnoreMarks, not behind an extension. Segoe UI and Arial wrap other scripts' kerning in extension lookups holding chained context positioning (type 8): 37 and 47 such subtables.
- **Every face has a 3/1 format 4 cmap;** `unitsPerEm` 2048 and long `loca` in all four above.

## How font parsers get broken

- **Real bugs:** FreeType CVE-2025-27363, an out-of-bounds write from a signed short widened into a size in variable-font subglyphs, exploited in the wild ([NVD](https://nvd.nist.gov/vuln/detail/CVE-2025-27363)); CVE-2020-15999, PNG sizes cut to 16 bits in color bitmaps, exploited through Chrome ([oss-security](https://www.openwall.com/lists/oss-security/2020/10/20/7)); four FreeType bugs from Project Zero in June 2026, among them 16-bit counters wrapping past 32767 contours and components ([oss-security](https://openwall.com/lists/oss-security/2026/06/06/1)); Duqu (CVE-2011-3402), kernel code from the TrueType hinting machine ([CERT](https://kb.cert.org/vuls/id/316553)); HarfBuzz CVE-2023-25193, quadratic time on runs of marks ([NVD](https://nvd.nist.gov/vuln/detail/cve-2023-25193)).
- **Fuzzing Windows' font code** ([Project Zero 2015](https://projectzero.google/2015/07/one-font-vulnerability-to-rule-them-all.html), [2016](https://projectzero.google/2016/06/a-year-of-windows-kernel-font-fuzzing-1_27.html)): one unchecked negative count in CFF's `blend` gave code execution in Adobe Reader and the Windows kernel; a year of fuzzing found 16 bugs in glyf, GPOS, hmtx, maxp, fpgm, OS/2, CFF and the bitmap tables, 15 by mutating one table at a time over 19507 fonts. Since Windows 10 1607, fonts are parsed in `fontdrvhost.exe`, an AppContainer, not the kernel ([ADV200006](https://portal.msrc.microsoft.com/en-us/security-guidance/advisory/adv200006)).
- **The kinds [inf]:** counts and sizes cut to 16 bits or wrapping; signed counts unchecked; offsets past the table; composite cycles and depth; the hinting and CFF machines.
- **OTS's checks on glyf** ([glyf.cc](https://raw.githubusercontent.com/khaledhosny/ots/main/src/glyf.cc)): rejects a `loca` not `numGlyphs + 1` long, contours ≤ −2, inverted boxes, end points not increasing, zero or overrunning repeats, reserved flag bits, coordinates past the glyph, components ≥ `numGlyphs` or naming themselves, over 0xFFFF points flattened. Exceeding `maxp`'s maxima only warns. A failing table rejects the whole font; unknown tables are dropped. At most 4095 tables, 1 GiB ([ots.h](https://raw.githubusercontent.com/khaledhosny/ots/main/src/ots.h)).
- **Limits shipped parsers set:**

| Parser | Composite depth | Points | Other |
|---|---|---|---|
| FreeType | 100 (5 in old versions) | Contours under 4095 | 1000000 hinting instructions a program |
| HarfBuzz ([hb-limits.hh](https://raw.githubusercontent.com/harfbuzz/harfbuzz/main/src/hb-limits.hh)) | 64 nesting, 64 components a glyph | 200000 | 35000 lookups visited; context 64 |
| OTS | None, each glyph visited once | 0xFFFF flattened | 1 GiB a file |

- **Fuzzing:** FreeType and HarfBuzz run libFuzzer targets on OSS-Fuzz; splitting FreeType's into small targets took coverage from 67% to 88% and found 39 bugs in two months ([notes](https://gist.github.com/cherusker/eba16df5670063f496317d8eb6396112)).

## Finding system fonts

- **Chromium on Windows** (Skia's [SkFontMgr_win_dw.cpp](https://github.com/google/skia/blob/main/src/ports/SkFontMgr_win_dw.cpp)): DirectWrite's system collection, never the registry; the default face from `SystemParametersInfoW(SPI_GETNONCLIENTMETRICS)` (Segoe UI, also `system-ui`); fallback by `IDWriteFontFallback::MapCharacters`. Sandboxed renderers ask the browser process for one family's files, sent as handles ([font proxy](https://www.chromium.org/developers/design-documents/directwrite-font-proxy/)); the design notes say creating an `IDWriteFont` for every font is costly.
- **Firefox on Windows** ([gfxDWriteFontList.cpp](https://github.com/mozilla-firefox/firefox/blob/main/gfx/thebes/gfxDWriteFontList.cpp)): DirectWrite's collection, cmaps read on demand; fallback by per-script lists (Arial first, Segoe UI Symbol, Yu Gothic, Malgun Gothic, Nirmala UI, Noto), then a layout through DirectWrite ([gfxWindowsPlatform.cpp](https://github.com/mozilla-firefox/firefox/blob/main/gfx/thebes/gfxWindowsPlatform.cpp)).
- **Per-user fonts** (Windows 10 1809 on): in `%LOCALAPPDATA%\Microsoft\Windows\Fonts`, listed under `HKCU` by full path; tools reading only the folder miss them ([matplotlib #12954](https://github.com/matplotlib/matplotlib/issues/12954)).
- **Default families on Windows:**

| | Chromium ([locale_settings_win.grd](https://chromium.googlesource.com/chromium/src/+/main/chrome/app/resources/locale_settings_win.grd)) | Firefox ([all.js](https://github.com/mozilla-firefox/firefox/blob/main/modules/libpref/init/all.js)) |
|---|---|---|
| Standard, serif | Times New Roman | Times New Roman (default: serif, 16 px) |
| Sans-serif | Arial | Arial |
| Monospace | Courier New | Consolas (13 px) |
| Cursive, fantasy | Comic Sans MS, Impact | Comic Sans MS |

- **Linux** (phase 15): Fontconfig's `FcFontMatch` and `FcFontSort`, with its disk cache ([fontconfig](https://www.freedesktop.org/wiki/Software/fontconfig/)).
- **Reading the file:** FreeType maps it (`CreateFileMapping`, `MapViewOfFile`), reading it whole only if mapping fails ([ftsystem.c](https://github.com/freetype/freetype/blob/master/builds/windows/ftsystem.c)); Skia maps first too ([SkStream.cpp](https://github.com/google/skia/blob/main/src/core/SkStream.cpp)). A mapped font costs only the pages touched, shared and droppable [inf].

## Fonts to test with

| Font | Licence | Size | For |
|---|---|---|---|
| Ahem (WPT `fonts/Ahem.ttf`) | Public domain, CC0 | about 22 KB | Exact boxes: 1000 units, ascent 800, descent 200; spaces of known widths ([Ahem](https://www.w3.org/Style/CSS/Test/Fonts/Ahem/)); WPT's reftests use it as a web font ([WPT](https://web-platform-tests.org/writing-tests/ahem.html)) |
| DejaVu Sans 2.37 | Bitstream Vera (free, like OFL) | 417746-byte zip ([release](https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-sans-ttf-2.37.zip)) | Many composites, GPOS kerning, a large cmap |
| Roboto 2.138 | Apache 2.0 | 4324398-byte zip ([release](https://github.com/googlefonts/roboto-2/releases/download/v2.138/roboto-unhinted.zip)) | Unhinted glyf, GPOS kerning |
| Source Sans 3.052R | OFL 1.1 | TTF zip 2478353, CFF 2387997 ([releases](https://github.com/adobe-fonts/source-sans/releases)) | Later: one design in both outline formats |

- **fontTools `ttx`** dumps any table as XML (`ttx -t cmap -t glyf`) to cross-check a parser ([ttx](https://fonttools.readthedocs.io/en/latest/ttx.html)). Microsoft's fonts cannot be redistributed, so tests read them from the machine, never the repo [inf].

## What Ocelot takes

- **Our own parser,** where every engine but Ladybird uses a library and Ladybird dropped its own; rule 13 names none for fonts. Only `glyf` outlines first: every system font here, 91% of web fonts. CFF, hinting, variations (beyond the default instance) and bitmap tables wait for what needs them.
- **Read lazily, as read-fonts does:** opening checks the directory and the small fixed tables (head, hhea, maxp, OS/2); a table is found when first asked for; every read through one bounds-checked reader, errors instead of crashes. Cost grows with the glyphs used, never the font's size.
- **Limits written down:** 64 components a glyph, nested ones counted (HarfBuzz), which bounds the nesting and ends a glyph naming itself; points under 0xFFFF (OTS); every count and size in 32 or 64 bits, offsets checked before following. Measured over 1.45 million glyphs on Windows: at most 27 components, 4 deep (DejaVu Sans), 1610 points; 310991 components placed by matching points, none scaled or turned.
- **Kerning as HarfBuzz decides:** GPOS pair lookups (formats 1 and 2, Coverage, ClassDef, extension, IgnoreMarks through GDEF) when the script has a `kern` feature; else `kern` format 0, trusting `nPairs`.
- **cmap by the spec's order:** format 12 over format 4; formats 0, 6, 13 and 14 later [inf].
- **Fonts reached through `platform/`:** a file mapped read-only, a page at a time; the engine sees only bytes.
- **Cost:** nothing idle; a mapped font touches a few 4 KB pages for its directory and small tables, then a page or so for each glyph's outline [inf]; no copies of the file.
