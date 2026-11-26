# Unicode data from the UCD

What character data a browser needs and when, where shipped engines get theirs, how to store it small and fast, and what Ocelot takes. Read on Nov 25, 2026. Marked **[inf]**: a reading of the cited source, not something it states.

## The Unicode Character Database

- **Unicode 18.0** was released on 2026-09-16: 13007 new characters, 172808 in all, three new scripts (Proto-Cuneiform numerals, Jurchen, Seal) ([Unicode 18.0](https://www.unicode.org/versions/Unicode18.0.0/)). The UCD's ReadMe says "final data files for version 18.0.0", dated 2026-09-01 ([UCD](https://www.unicode.org/Public/UCD/latest/ucd/)).
- **Changes that touch us:** UAX #14 adds rule LB12a (no break between BA and GL); EN DASH and FIGURE DASH move from Line_Break HH to BA, SOFT HYPHEN from BA to HH; UAX #29 revises GB9c.
- **`UCD.zip` is 5657953 bytes.** The files phase 1 reads, of `ucd/`: `LineBreak.txt` (260 KB), `EastAsianWidth.txt` (200 KB), `UnicodeData.txt` (2.1 MB: general category, simple case mappings, decompositions, bidi class), `emoji/emoji-data.txt` (106 KB: Extended_Pictographic, Emoji_Modifier). Later: `DerivedCoreProperties.txt` (identifiers, InCB), `auxiliary/GraphemeBreakProperty.txt` and `WordBreakProperty.txt`, `CaseFolding.txt`, `SpecialCasing.txt`, `DerivedNormalizationProps.txt`, `Scripts.txt`, `ScriptExtensions.txt`, `BidiMirroring.txt`, `BidiBrackets.txt`. Emoji sequences (for RegExp's `v` flag) and the IDNA table live outside the zip ([emoji](https://www.unicode.org/Public/emoji/latest/), [idna](https://www.unicode.org/Public/idna/latest/IdnaMappingTable.txt)).
- **Licence:** Unicode License V3: use, copy, modify, publish, distribute and sell, free, if the copyright and permission notice goes with all copies or their documentation; no endorsement, no warranty ([license.txt](https://www.unicode.org/license.txt)). Chromium lists it as SPDX `Unicode-3.0`.
- **Conformance tests the UCD ships:**

| File | Bytes | Test cases | For |
|---|---|---|---|
| `auxiliary/LineBreakTest.txt` | 3178750 | 19346 | UAX #14 (phase 1) |
| `auxiliary/GraphemeBreakTest.txt` | 137090 | 853 | UAX #29 graphemes |
| `auxiliary/WordBreakTest.txt` | 322136 | 1944 | UAX #29 words |
| `NormalizationTest.txt` | 2863708 | 20171 | NFC, NFD, NFKC, NFKD |
| `BidiTest.txt`, `BidiCharacterTest.txt` | 7.6 MB, 6.6 MB | | UAX #9 (phase 11) |

## What each feature needs

| Feature (phase) | Properties |
|---|---|
| Line breaking, UAX #14 (1) | Line_Break (49 classes); East_Asian_Width (LB30); General_Category, only Pi, Pf (LB15a/b) and Cn (LB30b); Extended_Pictographic (LB30b). LB9 attaches CM and ZWJ by Line_Break class, so graphemes are not needed [inf] |
| Caret movement, deletion, `word-break`, `text-transform: capitalize` (3) | Grapheme_Cluster_Break, Indic_Conjunct_Break (from Script_Extensions in 18.0), Word_Break, Extended_Pictographic |
| Case mapping: `text-transform`, JS `toUpperCase` (3, 6) | `UnicodeData.txt`'s simple mappings, `SpecialCasing.txt` (Final_Sigma needs Cased and Case_Ignorable), `CaseFolding.txt` for RegExp `/i` |
| JS `normalize`, URL hosts (4, 6) | Decompositions, `CompositionExclusions.txt`, NFC_QC and NFKC_QC; UTS #46 for hosts [inf] |
| JS RegExp `\p{...}` (6) | 53 binary properties, General_Category, Script, Script_Extensions; 7 emoji properties of strings for the `v` flag ([ECMA-262](https://tc39.es/ecma262/multipage/text-processing.html)). Conformance asks for "the latest version of the Unicode Standard" |
| JS identifiers (6) | ID_Start, ID_Continue |
| Bidi, UAX #9 (11) | Bidi_Class, Bidi_Mirroring_Glyph, Bidi_Paired_Bracket |

**UAX #14 no longer has a pair table.** Revision 57 (Unicode 18.0) replaced §7 with "Deleted. (Formerly was: Pair Table-Based Implementation)": the rules LB1 to LB31 (with LB8a, LB12a, LB15a-d, LB19a, LB20a, LB21a/b, LB23a, LB28a, LB30a/b) are the definition ([UAX #14](https://www.unicode.org/reports/tr14/)).

## Where shipped engines get it

| Engine | Unicode data | Generated |
|---|---|---|
| Chromium | ICU 78.2 (Unicode 17 [inf]); Blink's fast line-break table for low characters built into a UCPTrie by `character_property_data_generator.cc`, linking ICU | At build time ([README.chromium](https://chromium.googlesource.com/chromium/deps/icu/+/refs/heads/main/README.chromium), [text_break_iterator.cc](https://chromium.googlesource.com/chromium/src/+/refs/heads/main/third_party/blink/renderer/platform/text/text_break_iterator.cc)) |
| V8 | ICU for case mapping and `\p{}`; without Intl support, no `\p` at all; its own `unicode.cc` tables date from 2014 | ([regexp-parser.cc](https://chromium.googlesource.com/v8/v8/+/refs/heads/main/src/regexp/regexp-parser.cc)) |
| WebKit | ICU `ubrk`, plus a committed 180 KB pair table for `!` to U+00FF | Committed ([BreakablePositions.cpp](https://github.com/WebKit/WebKit/blob/main/Source/WebCore/rendering/BreakablePositions.cpp)) |
| JavaScriptCore | The raw UCD 17.0.0 files committed in `Source/JavaScriptCore/ucd/` (13 files); Python scripts make the identifier, `\p` and case-folding tables | At build time ([ucd/](https://github.com/WebKit/WebKit/tree/main/Source/JavaScriptCore/ucd), [DerivedSources.make](https://github.com/WebKit/WebKit/blob/main/Source/JavaScriptCore/DerivedSources.make)) |
| Firefox | ICU for most properties; line breaking by ICU4X's `LineSegmenter` since Firefox 122; `genUnicodePropertyData.pl` only for "a couple of properties not readily exposed via ICU" | Committed ([LineBreaker.cpp](https://searchfox.org/mozilla-central/source/intl/lwbrk/LineBreaker.cpp), [bug 1854032](https://bugzilla.mozilla.org/show_bug.cgi?id=1854032)) |
| SpiderMonkey | `make_unicode.py` downloads `UCD.zip` for a chosen version; output says "Unicode version: 17.0.0" | Committed ([make_unicode.py](https://hg-edge.mozilla.org/mozilla-central/raw-file/tip/js/src/util/make_unicode.py)) |
| Ladybird | Its own UCD generators until June 2024, then ICU: normalization and IDNA ([#201](https://github.com/LadybirdBrowser/ladybird/pull/201), 1676 lines gone), case mapping ([#219](https://github.com/LadybirdBrowser/ladybird/pull/219)), properties, "yeet the UCD" ([#239](https://github.com/LadybirdBrowser/ladybird/pull/239)) | |
| Servo | ICU4X crates (`icu_segmenter`, `icu_properties`, `icu_casemap`), `unicode-bidi`, `unicode-segmentation` | ([Cargo.toml](https://github.com/servo/servo/blob/main/Cargo.toml)) |

**Engines on ICU lag:** Chromium and SpiderMonkey are still on Unicode 17 two months after 18.0 [inf from their version headers].

## Storing it

- **Multistage tables** (Unicode Standard §5.1.2, [Multistage Tables](https://www.unicode.org/versions/Unicode16.0.0/core-spec/chapter-5/#G7642)): a first stage indexes blocks of a second; identical blocks are stored once, so mostly-uniform data shrinks; no tests or branches, so access "approaches the simple array access". A flat table would be 1114112 entries.
- **ICU's UCPTrie** (ICU 63, [design](https://unicode-org.github.io/icu/design/struct/utrie), [ucptrie.h](https://github.com/unicode-org/icu/blob/main/icu4c/source/common/unicode/ucptrie.h)): "fast" type, two stages 10:6 over the BMP (blocks of 64, lookup `data[index[c >> 6] + (c & 63)]`); "small" type, two stages only to U+0FFF; above, four stages 6:5:5:4; past `highStart` every code point has one `highValue`. ASCII is direct. Values 8, 16 or 32 bits. About 14% (fast) and 34% (small) smaller than the older UTrie2; no published nanoseconds.
- **ICU4X's tries** (same format, zero-copy), real sizes ([data](https://github.com/unicode-org/icu4x/tree/main/provider/data/properties/data)): Line_Break 15460 bytes, General_Category 17980, Script 26256, East_Asian_Width 5072, Grapheme_Cluster_Break 7932; Extended_Pictographic 968 as a range list.
- **Several properties in one value:** ICU4C maps each code point to three 32-bit words packing East_Asian_Width, Script, Line_Break, Word_Break, Grapheme_Cluster_Break and 32 binary properties ([uprops.h](https://github.com/unicode-org/icu/blob/main/icu4c/source/common/uprops.h)). ICU4X's line segmenter stores one byte a code point, feeding a state table, 26577 bytes in all (below).
- **Rust's standard library** stores binary properties as range "skiplists" (Alphabetic 1763 bytes, XID_Start 1605) or deduplicated bitsets (Lowercase 981), 15290 bytes in all; a raw bitset would be "over 17 kilobytes per set" ([unicode_data.rs](https://github.com/rust-lang/rust/blob/master/library/core/src/unicode/unicode_data.rs)).
- **Measured once:** SerenityOS moved from range tables with binary search to two-stage tables: its benchmark went from 3.576 s to 1.020 s, the library from 2.7 to 2.9 MB ([commit 0652cc4](https://github.com/SerenityOS/serenity/commit/0652cc4)). Its 16:8 split is coarse; blocks of 64 share better [inf].

## How line breakers read characters

**Every shipped breaker reads one derived class per character, never several properties.** The class folds in what the rules ask beyond Line_Break; a table then gives the break between two classes. No engine publishes nanoseconds for it.

| Engine | Per character | Classes | Data |
|---|---|---|---|
| ICU4C | One trie read (`UCPTRIE_FAST_GET`, 8 or 16 bits by the data), one state-row read (`row->fNextState[category]`) | Sets in the rule file over properties: `$EastAsian = [\p{ea=F}\p{ea=W}\p{ea=H}]`, `$CM` with ZWJ and the Mn/Mc of SA; LB30 written `[$OP - $EastAsian]`; LB9 by chained rules `$CAN_CM $CM*` | ([rbbi.cpp](https://github.com/unicode-org/icu/blob/main/icu4c/source/common/rbbi.cpp), [line.txt](https://github.com/unicode-org/icu/blob/main/icu4c/source/data/brkitr/rules/line.txt), [break rules](https://unicode-org.github.io/icu/userguide/boundaryanalysis/break-rules.html)) |
| ICU4X | One trie read (`property_table.get32`), one pair read (`get_break_state_from_table(left, right)`); states for longer rules, rolled back on no match; LB9 keeps the base class (`lb9_left`); lookahead for LB15a, LB15c, LB18, LB20a | 68 code-point classes, Line_Break split: `OP`/`OP_EASTASIAN`, `QU`/`QU_PI`/`QU_PF`, `ID_CN`, `XX_EXTPICT`, `SA_MC_MN`, `AL_DOTTED_CIRCLE`; 101 with the states (start and end of text, 99 and 100) | 26577 bytes; the trie is UCPTrie's small type, `high_start` 918016 ([v3.rs](https://github.com/unicode-org/icu4x/blob/main/components/segmenter/src/line/v3.rs), [data](https://github.com/unicode-org/icu4x/blob/main/provider/data/segmenter/data/segmenter_break_line_v3.rs.data)) |
| Blink | Both characters in `!` to U+00FF: one bit of `kFastLineBreakTable[223][28]` (6244 bytes, by character, not class), filled from ICU's answers for every pair, ASCII by hand; otherwise ICU | Its own 16-bit trie holds other bits (CJK, han kerning, east-asian spacing): 10 used | "for enhanced speed. For ASCII characters, it is also for compatibility" ([text_break_iterator.cc](https://chromium.googlesource.com/chromium/src/+/refs/heads/main/third_party/blink/renderer/platform/text/text_break_iterator.cc), [character_property_data_generator.cc](https://chromium.googlesource.com/chromium/src/+/refs/heads/main/third_party/blink/renderer/platform/text/character_property_data_generator.cc)) |

- **The trie's cost:** the fast type reads two arrays below U+10000, the small type four from U+1000 to U+FFFF, both four above ([cptrie.rs](https://github.com/unicode-org/icu4x/blob/main/components/collections/src/codepointtrie/cptrie.rs)). ICU found "little difference" for BMP characters against UTrie2 ([utrie](https://unicode-org.github.io/icu/design/struct/utrie)).
- **Four lookups against one is unmeasured** anywhere read; ICU4X has Criterion benchmarks (English, Thai, mixed; Latin-1, UTF-8, UTF-16) without published numbers ([bench.rs](https://github.com/unicode-org/icu4x/blob/main/components/segmenter/benches/bench.rs)).

## What Ocelot takes

- **Unicode 18.0, generated by hand from the UCD,** as SpiderMonkey and JavaScriptCore do and as Ladybird did before ICU: no ICU (rule 13 does not name it). The newest version from the start, where engines on ICU lag.
- **One trie for every property,** UCPTrie's fast form: two stages 10:6 over the BMP, ASCII direct, a deeper path for the other planes, one value past `highStart`. A Python script in `tools/` builds it, deduplicating blocks; C++ reads it with two dependent loads in the BMP.
- **The builder takes any value a code point,** so the line breaker gets its own trie of derived classes (as ICU4C and ICU4X), one read a character, beside the property tries; ours measured against four reads with `LineBreakTest.txt` text [inf].
- **Phase 1 needs four properties:** Line_Break, East_Asian_Width, General_Category and Extended_Pictographic, for UAX #14 with `LineBreakTest.txt` as the oracle. The rest comes with what uses it.
- **Cost, measured:** Line_Break 26883 bytes, General_Category 29879, East_Asian_Width 9137, Extended_Pictographic 4915: 71 KB of read-only data in the program, about 1.8 times ICU4X's, whose small layout reads four arrays for U+1000 to U+FFFF where ours reads two. Paged in only where text touches it, a few 4 KB pages a table for Latin text [inf]; nothing at idle; per character, two memory loads in the BMP.
