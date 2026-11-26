# Kerning

Covers: `src/text/coverage`, `src/text/class_def`, `src/text/glyph_definitions`, `src/text/layout_table`, `src/text/pair_lookup`, `src/text/kerning`

How far apart two glyphs sit: GPOS's kern lookups, the tables they share, GDEF's say over which glyphs they skip. Split from `text.md`, which covers the rest of reading a font and the dumps these tests compare against. The plan, the spec's and HarfBuzz's rules, and what Windows' fonts hold: `docs/research/KERNING.md`.

## Coverage and classes (`text/coverage.h`, `text/class_def.h`)

The tables GPOS's lookups share ([common tables](https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2)), each read from the offset to it and checked whole once (the user's pick, as cmap), so a lookup is a binary search with nothing left to check.

- **`Coverage`:** `indexOf(glyph)` gives its Coverage Index or nothing; `size()` how many it covers. Format 1 glyphs strictly increasing; format 2 ranges sorted, apart, each start at most its end and each `startCoverageIndex` the count before it, so indices run from 0 without gaps. Else `BadCoverage`.
- **`ClassDef`:** `classOf(glyph)`, 0 for any not listed; one made by default lists none. Format 1 its array inside the table; format 2 ranges as Coverage's. Else `BadClassDef`.
- **Cost:** views, no copy; reading checks each entry once; a lookup is a binary search over the entries.

## GDEF (`text/glyph_definitions.h`)

`readGlyphDefinitions(font)` gives `GlyphDefinitions`, GDEF's parts that say which glyphs a lookup skips ([gdef](https://learn.microsoft.com/en-us/typography/opentype/spec/gdef)), each empty without GDEF or with a null offset:

- **`glyphClasses`:** the glyph class definition (`GlyphClass`: base 1, ligature 2, mark 3, component 4).
- **`markAttachClasses`:** each mark's attachment class, which a lookup flag's high byte names.
- **`markGlyphSets`:** version 1.2's sets, a Coverage each at an Offset32 from the MarkGlyphSets table; read from minor version 2, whose header holds their offset.
- **Refused:** a header under version 1.0's 12 bytes (1.2's 14 from minor version 2) or of a major version but 1, a MarkGlyphSets table of format but 1 or its offsets past the table: `BadGdef`; a broken class definition or set gives its own error.
- **`skips(glyph, flag, markFilteringSet)`:** in the spec's order, which HarfBuzz keeps: a base glyph or ligature when the flag ignores its class; a mark under IGNORE_MARKS, which overrides the rest; else one outside the mark filtering set, which overrides the attachment class (every mark for a set index past the sets, as HarfBuzz); else one of another attachment class than the flag names. Components and unlisted glyphs never.

## GPOS's lists (`text/layout_table.h`)

`readGpos(font)` gives a `LayoutTable`, the lists GPOS and later GSUB share: scripts to language systems to features, features to lookups ([common tables](https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2)). `MissingTable` without GPOS. `LayoutTable::read(table, extensionType)` takes the Extension type, 9 in GPOS, 7 in GSUB.

- **Checked when read, `BadLayoutTable` when broken:** the header (major version 1, any minor), each list's records inside the table, each Script table's 4-byte header, each default language system's feature indices inside the FeatureList, each feature's lookup indices inside the LookupList. A null list offset is an empty list, as HarfBuzz. Other language systems are not read yet, so not checked.
- **`lookupIndices(script, feature)`:** the lookups the script's default language system runs for the feature, every feature of that tag joined, sorted and each once: LookupList order, the order lookups run in. The first record of a script's tag decides, by a linear search (a few dozen records). None for a script not listed or without a default language system. `hasScript(script)`: whether a record has the tag, whatever its features.
- **`lookup(index)`, `BadLookup` when broken:** a `Lookup` of type, flag (`lookupFlag::ignoreMarks` and the rest), mark filtering set and subtables, each a view from its start to the table's end for its type's reader to check. Its header, offsets and the mark filtering set its flag promises must lie inside. An Extension's subtables are followed: format 1, not itself an extension, one type for all, its 32-bit offset inside; the lookup reads as that type. Checked when asked, so a broken lookup is dropped alone (the user's pick); an index past `lookupCount()` is the caller's bug and throws.
- **Cost:** reading checks each script's default language system and each feature once, a few hundred bytes; `lookupIndices` allocates its one vector; `lookup` one vector of subtables.

## Pair lookups (`text/pair_lookup.h`)

`PairLookup::read(lookup)` reads a GPOS type 2 lookup ([pair adjustment](https://learn.microsoft.com/en-us/typography/opentype/spec/gpos#lookup-type-2-subtable-pair-adjustment-positioning)), an extension's already followed; any other type is the caller's bug and throws. Each `PairSubtable` is checked whole when read; the first broken one refuses the lookup with its error (`BadLookup`, `BadCoverage`, `BadClassDef`), so kerning drops that lookup alone. It keeps the lookup's `flag()` and `markFilteringSet()`.

- **`adjustment(left, right)`:** a `PairAdjustment` (a `ValueRecord` of x and y placement and advance for each glyph, 32-bit so lookups add with `+=`) from the first subtable that matches, or nothing. Device tables are skipped. `positionsSecond` when valueFormat2 names any field, as HarfBuzz, which then starts the next pair after the second glyph.
- **Format 1:** the left glyph's PairSet by its Coverage Index, a binary search there for the right; matches only a listed right glyph. Checked: one PairSet for each covered glyph, each inside, its second glyphs strictly increasing.
- **Format 2:** a covered left glyph matches any right, unlisted glyphs being class 0; the cell `class1 × class2Count + class2`. A class past the matrix matches nothing, as HarfBuzz, so the next subtable is asked. Checked: both ClassDefs, the matrix inside.
- **Refused in both:** a format but 1 or 2, value format bits the spec reserves (above `0x00FF`), a null Coverage or ClassDef offset (the spec gives none; HarfBuzz reads one as empty).
- **Cost:** views, no copy; a pair is a Coverage search, then a PairSet search or two class searches. DejaVu's two lookups over 3 million pairs take 0.13 s in release, dump reading included.

## Kerning a run (`text/kerning.h`)

`Kerning::read(font, script)` gives a font's GPOS kerning for one script, read once per font and script; `apply(glyphs, adjustments)` adds each glyph's kerning to the caller's span, one `ValueRecord` a glyph (the user's pick: no allocation per run, as a shaper's position buffer).

- **The script:** the one asked if GPOS lists it, else the first listed of `DFLT`, `dflt` (a misspelling many fonts use) and `latn` (old fonts put every script there), as HarfBuzz's `hb_ot_layout_table_select_script`. A listed script without `kern` has no GPOS kerning; there 5e's `kern` table will apply.
- **The lookups:** its `kern` feature's, in LookupList order. A broken one is dropped alone; single and contextual positioning (types 1 and 8) are not run yet. No GPOS or a broken one gives none; a broken GDEF reads as none, so nothing is skipped: HarfBuzz reads broken tables as empty.
- **Applying:** each lookup over the whole run before the next, values adding. A glyph the lookup skips (`GlyphDefinitions::skips`) starts no pair; else its pair is the next glyph not skipped. No match moves on one glyph; a match to its second glyph, or past it when `positionsSecond`, as HarfBuzz's forward pass.
- **Not yet:** without GDEF's classes no glyph is a mark; HarfBuzz then guesses classes from the characters' General_Category, which comes with Latin shaping (`ROADMAP.md`).
- **Cost:** reading keeps the lookups' small vectors and GDEF's views, a few hundred bytes for DejaVu; applying grows with the run's length times the lookups, a few binary searches a glyph. Nothing idle. DejaVu's 5454-glyph run of every pair, kerned three times, takes 0.03 s in release with the dump read.

## Tests

- **Coverage and classes:** `tests/coverage_test.cpp` and `class_def_test.cpp` check each format's lookups at both sides of each range and glyph 65535, each refusal, every cut of a table (`coverageFormat1`, `classDefFormat2` in the builder).
- **GDEF:** `tests/glyph_definitions_test.cpp` reads each part (`gdefTable` in the builder, of `GdefFields`), mark glyph sets by version, each refusal, which glyphs each flag skips in the spec's order; every DejaVu Sans glyph's class against the dump.
- **GPOS's lists:** `tests/layout_table_test.cpp` checks every DejaVu Sans script's kern lookups and each lookup's type, flag and subtable count against the dump; by hand (`layoutTable`, `extensionSubtable` in the builder), features joined, the first script record deciding, `hasScript`, extensions followed, each refusal, and every cut of a table never throwing.
- **Pair lookups:** `tests/pair_lookup_test.cpp` checks both DejaVu Sans kern lookups against the dump, every left glyph it names with every right and every left with each right it names (a pair it omits must give nothing or zeros); by hand (`pairPosFormat1`, `pairPosFormat2` in the builder), each format, every value field with device offsets between, the first matching subtable deciding, an extension, each refusal, every cut never throwing.
- **Kerning:** `tests/kerning_test.cpp` reads the dumps' kerning lines back (`FontDump::kernScripts`, `kernLookups`, `glyphClasses`, `kernSubtables`: DejaVu's 20 scripts, 2727 pairs each way, 6250 classes; none in Ahem); kerns one run of every DejaVu pair for `latn`, `cyrl` and an unlisted script against the dump's pairs added up; by hand, each step of the script's choice, lookups adding, `positionsSecond`, marks skipped, a broken GDEF, a broken lookup dropped alone.
