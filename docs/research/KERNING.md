# Kerning: GPOS pair lookups and the kern table

What OpenType's kerning tables hold, how HarfBuzz picks between them, what the fonts on this Windows 11 machine use, and what Ocelot takes. Split from `FONTS.md`, which covers the rest of reading a font. Read on Nov 26, 2026. Marked **[inf]**: a reading of the cited source, not something it states.

## The tables (OpenType 1.9.1)

- **kern** ([Microsoft](https://learn.microsoft.com/en-us/typography/opentype/spec/kern), [Apple](https://developer.apple.com/fonts/TrueType-Reference-Manual/RM06/Chap6kern.html)): two header layouts, told apart by the first u16 (0 Microsoft, 1 Apple) [inf]. "Format 0 is the only subtable format supported by Windows": pairs `{left, right, value}` sorted by `left << 16 | right`, for binary search. The subtable length is a u16 and overflows: trust `nPairs` (17 such subtables on Windows, `FONTS.md`'s table of faces).
- **GPOS** ([gpos](https://learn.microsoft.com/en-us/typography/opentype/spec/gpos), [common tables](https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2)): ScriptList → LangSys → feature indices; FeatureList → lookup indices; lookups run in LookupList order, the first matching subtable wins. Kerning is feature `kern`, lookup type 2:
  - **Pair format 1:** a PairSet per covered first glyph, `{second, value1, value2}` sorted by second. **Format 2:** two ClassDefs, a `class1Count × class2Count` matrix (class 0 included).
  - **ValueFormat:** bits x-placement, y-placement, x-advance, y-advance, then device offsets; 2 bytes a set bit, in that order. Coverage formats 1 (glyph list) and 2 (ranges); ClassDef formats 1 (array) and 2 (ranges), unlisted glyphs class 0.
  - **Type 9, extension:** a 32-bit offset to a subtable of another type, for tables past 16-bit offsets.
  - **Lookup flag IgnoreMarks** (8) skips glyphs GDEF calls marks.
- **kern or GPOS:** the spec gives no rule. HarfBuzz applies `kern` only when GPOS has no `kern` feature for the script ([hb-ot-shape.cc](https://raw.githubusercontent.com/harfbuzz/harfbuzz/main/src/hb-ot-shape.cc)); Verdana and Trebuchet, GPOS without `kern` beside a `kern` table, were the case ([2010](https://lists.freedesktop.org/archives/harfbuzz/2010-July/000741.html)).

## The fonts on this Windows 11 machine, measured

- **Latin kerning is one plain pair lookup,** flag IgnoreMarks, not behind an extension. Segoe UI and Arial wrap other scripts' kerning in extension lookups holding chained context positioning (type 8): 37 and 47 such subtables. Per-font numbers: the table in `FONTS.md`.
- **Over 167 faces:** 98 kern Latin through GPOS, 87 of them with one lookup; 26 have GPOS without Latin kerning, 25 of those a `kern` table, so the fallback matters. 241 kerning subtables sit behind extensions. Value formats 4 and 0 (339 subtables), 68 and 0 (Segoe UI Variable, device offsets skipped); flags 8 (95), 0 (22), 16 (1, a mark filtering set). 6 contextual subtables (type 8) in Latin kerning.
- **The structures keep the spec's order** (raw bytes walked over 166 faces): 520 Coverage tables (160 format 1, 360 format 2) and 738 ClassDefs (20 format 1, 718 format 2) in the kern lookups, and every GDEF glyph class definition, all sorted, none overlapping; every format 2 Coverage's `startCoverageIndex` the count before it. `kern` is never a language system's required feature; one script has no default language system. GDEF versions 1.0 (135), 1.2 (12), 1.3 (3); GPOS all 1.0.
- **Kern lookups of every script:** subtable types 2 (520), 8 (1122) and 1 (5); flags 0 (261), 8 (162), 9 (58), mark filtering sets 16 (7), mark attachment types 256 to 2305 (20 lookups, some with right-to-left, 1).

## What Ocelot takes

- **Kerning as HarfBuzz decides:** GPOS pair lookups (formats 1 and 2, Coverage, ClassDef, extension, IgnoreMarks through GDEF) when the script has a `kern` feature; else `kern` format 0, trusting `nPairs`.
- **Checked whole once (the user's pick):** each Coverage, ClassDef and lookup when first read, so lookups are binary searches with no check left; a broken lookup is dropped alone (the user's pick, near HarfBuzz, which neuters broken offsets), the rest of the font's kerning kept. Every font measured keeps the rules checked.
- **Glyphs skipped as the spec orders** ([lookup flags](https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2#lookup-table)): IGNORE_MARKS "supersedes any mark filtering set or mark attachment class"; a mark filtering set "supersedes any mark attachment class". HarfBuzz checks in that order, a mark's attachment class from GDEF's mark attachment ClassDef, a set's glyphs from GDEF 1.2's MarkGlyphSets (Coverages at Offset32s from that table), a set index past them covering nothing ([GDEF.hh](https://raw.githubusercontent.com/harfbuzz/harfbuzz/main/src/OT/Layout/GDEF/GDEF.hh)).
- **The script, as HarfBuzz picks it** ([hb-ot-layout.cc](https://raw.githubusercontent.com/harfbuzz/harfbuzz/main/src/hb-ot-layout.cc), `hb_ot_layout_table_select_script`): the run's own if listed, else "`DFLT`, `dflt`, and `latn` tags are tried in that order".
- **Later:** contextual (type 8) and single (type 1) kerning, device tables; glyph classes guessed from General_Category when GDEF has none, as HarfBuzz, with Latin shaping.
