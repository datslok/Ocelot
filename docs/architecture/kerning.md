# Kerning

Covers: `src/text/coverage`, `src/text/class_def`, `src/text/glyph_definitions`, `src/text/layout_table`, `src/text/pair_lookup`, `src/text/kern_table`, `src/text/kerning`

How far apart two glyphs sit: GPOS's kern lookups, the tables they share, the older `kern` table, GDEF's say over which glyphs they skip. Split from `text.md`, which covers the rest of reading a font and the dumps these tests compare against. The plan, the spec's and HarfBuzz's rules, and what Windows' fonts hold: `docs/research/KERNING.md`.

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
- **`hasGlyphClasses`:** whether GDEF has a glyph class definition (a non-null offset), as HarfBuzz's `has_glyph_classes`; a broken GDEF reads as none.
- **`GlyphProperties`:** a glyph's class and its attachment class, which `skips` reads for marks alone, as HarfBuzz keeps it for marks only: `propertiesOf(glyph)` reads GDEF's; `synthesizedProperties(codePoint, defaultIgnorable)` makes them for a font without glyph classes, as `hb_synthesize_glyph_classes`: Mn and not default-ignorable a mark ("at least for the Mongolian variation selectors, looks like Uniscribe marks them as non-mark"; CGJ too), the rest base glyphs, no attachment class.
- **`skips(glyph, properties, flag, markFilteringSet)`:** by the properties, in the spec's order, which HarfBuzz keeps: a base glyph or ligature when the flag ignores its class; a mark under IGNORE_MARKS, which overrides the rest; else one outside the mark filtering set, which overrides the attachment class (every mark for a set index past the sets, as HarfBuzz); else one of another attachment class than the flag names. Components and unlisted glyphs never.

## GPOS's lists (`text/layout_table.h`)

`readGpos(font)` gives a `LayoutTable`, the lists GPOS and later GSUB share: scripts to language systems to features, features to lookups ([common tables](https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2)). `MissingTable` without GPOS. `LayoutTable::read(table, extensionType)` takes the Extension type, 9 in GPOS, 7 in GSUB.

- **Checked when read, `BadLayoutTable` when broken:** the header (major version 1, any minor), each list's records inside the table, each Script table's 4-byte header, each default language system's feature indices inside the FeatureList, each feature's lookup indices inside the LookupList. A null list offset is an empty list, as HarfBuzz. Other language systems are not read yet, so not checked.
- **`lookupIndices(script, feature)`:** the lookups the script's default language system runs for the feature, every feature of that tag joined, sorted and each once: LookupList order, the order lookups run in. The first record of a script's tag decides, by a linear search (a few dozen records). None for a script not listed or without a default language system. `hasScript(script)`: whether a record has the tag, whatever its features; `hasFeature(script, feature)`: whether its default language system lists a feature of the tag, whatever its lookups.
- **`lookup(index)`, `BadLookup` when broken:** a `Lookup` of type, flag (`lookupFlag::ignoreMarks` and the rest), mark filtering set and subtables, each a view from its start to the table's end for its type's reader to check. Its header, offsets and the mark filtering set its flag promises must lie inside. An Extension's subtables are followed: format 1, not itself an extension, one type for all, its 32-bit offset inside; the lookup reads as that type. Checked when asked, so a broken lookup is dropped alone (the user's pick); an index past `lookupCount()` is the caller's bug and throws.
- **Cost:** reading checks each script's default language system and each feature once, a few hundred bytes; `lookupIndices` allocates its one vector; `lookup` one vector of subtables.

## Pair lookups (`text/pair_lookup.h`)

`PairLookup::read(lookup)` reads a GPOS type 2 lookup ([pair adjustment](https://learn.microsoft.com/en-us/typography/opentype/spec/gpos#lookup-type-2-subtable-pair-adjustment-positioning)), an extension's already followed; any other type is the caller's bug and throws. Each `PairSubtable` is checked whole when read; the first broken one refuses the lookup with its error (`BadLookup`, `BadCoverage`, `BadClassDef`), so kerning drops that lookup alone. It keeps the lookup's `flag()` and `markFilteringSet()`.

- **`adjustment(left, right)`:** a `PairAdjustment` (a `ValueRecord` of x and y placement and advance for each glyph, 32-bit so lookups add with `+=`) from the first subtable that matches, or nothing. Device tables are skipped. `positionsSecond` when valueFormat2 names any field, as HarfBuzz, which then starts the next pair after the second glyph.
- **Format 1:** the left glyph's PairSet by its Coverage Index, a binary search there for the right; matches only a listed right glyph. Checked: one PairSet for each covered glyph, each inside, its second glyphs strictly increasing.
- **Format 2:** a covered left glyph matches any right, unlisted glyphs being class 0; the cell `class1 × class2Count + class2`. A class past the matrix matches nothing, as HarfBuzz, so the next subtable is asked. Checked: both ClassDefs, the matrix inside.
- **Refused in both:** a format but 1 or 2, value format bits the spec reserves (above `0x00FF`), a null Coverage or ClassDef offset (the spec gives none; HarfBuzz reads one as empty).
- **Cost:** views, no copy; a pair is a Coverage search, then a PairSet search or two class searches. DejaVu's two lookups over 3 million pairs take 0.13 s in release, dump reading included.

## The kern table (`text/kern_table.h`)

`readKernTable(font)` gives the `kern` table's subtables that kern horizontal text ([Microsoft](https://learn.microsoft.com/en-us/typography/opentype/spec/kern), [Apple](https://developer.apple.com/fonts/TrueType-Reference-Manual/RM06/Chap6kern.html)), in the file's order. `MissingTable` without one; `BadKern` for a header cut short or of a version but Microsoft's 0 and Apple's 1.0.

- **Both headers:** Microsoft's (16-bit counts and lengths, format then flags in the coverage field) and Apple's (32-bit, flags then format), as HarfBuzz reads them.
- **Left out, as HarfBuzz:** any format but 0; Microsoft's subtables without the horizontal bit; Apple's vertical and variation ones; cross-stream ones in both, which HarfBuzz skips beside GPOS and we always (none on Windows). Minimum and override are not read.
- **Noted, not run** (`KernTable`): `hasStateMachine` for a format 1 subtable anywhere, `hasCrossStream` for a cross-stream one of either header's flag, whether read or not; HarfBuzz reads them to decide marks (`hb_ot_layout_has_machine_kerning`, `has_cross_kerning`).
- **Lengths:** each subtable is found at the last one's start plus its length; the last one's length is not read, as fonts past 64 KB wrap it (16 on Windows) or clamp it (Corbel Bold). A length short of its subtable's header ends the table there, the subtables before kept.
- **Checked whole once:** format 0's pairs inside the subtable's length (the last's inside the table) and strictly increasing by left then right; else that subtable alone is dropped.
- **`KernSubtable`:** `value(left, right)` by a binary search on `left << 16 | right`; `adjustment(left, right)` splits it as HarfBuzz does: `value >> 1` onto the first glyph's advance, the rest onto the second's advance and x placement, so the glyphs land as with the whole value on the first, the boundary between them halfway (the user's pick).
- **Cost:** views, no copy; reading checks each pair once; a pair is one binary search a subtable.

## Kerning a run (`text/kerning.h`)

`Kerning::read(font, script)` gives a font's kerning for one script, read once per font and script: GPOS's pair lookups (`lookupCount()`) or the `kern` table's subtables (`kernSubtableCount()`), never both. `apply(glyphs, adjustments)` takes `GlyphToKern`s (a glyph, whether it stands for a default-ignorable, and its `GlyphProperties`) and adds each glyph's kerning to the caller's span, one `ValueRecord` a glyph (the user's pick: no allocation per run, as a shaper's position buffer).

- **The script:** the one asked if GPOS lists it, else the first listed of `DFLT`, `dflt` (a misspelling many fonts use) and `latn` (old fonts put every script there), as HarfBuzz's `hb_ot_layout_table_select_script`.
- **GPOS or `kern`, as HarfBuzz decides:** GPOS's lookups when the chosen script has a `kern` feature, even one whose lookups are all broken; else the `kern` table: no GPOS, a broken one, no script chosen, or the chosen one without `kern`.
- **GPOS's lookups:** its `kern` feature's, in LookupList order. A broken one is dropped alone; single and contextual positioning (types 1 and 8) are not run yet. A broken GDEF reads as none, so nothing is skipped: HarfBuzz reads broken tables as empty.
- **Applying:** each lookup or subtable over the whole run before the next, values adding, by one forward pass. In GPOS a glyph skipped (`GlyphDefinitions::skips`, by the lookup's flag) starts no pair; the `kern` table runs as IgnoreMarks but, as HarfBuzz's `hb_kern_machine_t`, checks only the glyphs after the first, so a mark starts a pair there. Else a glyph's pair is the next glyph neither skipped nor a default-ignorable, which HarfBuzz's matcher passes over in GPOS and the `kern` table alike (`may_skip`); a default-ignorable still starts a pair. No match moves on one glyph; a match to its second glyph, or past it when `positionsSecond`, as HarfBuzz's forward pass.
- **Marks, as `hb_ot_shape_planner_t::compile` decides:** `zeroesMarks()` unless the `kern` table kerns and has a state machine; `shiftsZeroedMarks()` only without GPOS (missing or broken) and, when the `kern` table kerns, without a cross-stream subtable. The shaper does the zeroing (`shaping.md`).
- **Cost:** reading keeps the lookups' or subtables' small vectors and GDEF's views, a few hundred bytes for DejaVu; applying grows with the run's length times the lookups, a few binary searches a glyph. Nothing idle. DejaVu's 5454-glyph run of every pair, kerned three times, takes 0.03 s in release with the dump read; by its `kern` table, 0.03 s too.

## Tests

- **Coverage and classes:** `tests/coverage_test.cpp` and `class_def_test.cpp` check each format's lookups at both sides of each range and glyph 65535, each refusal, every cut of a table (`coverageFormat1`, `classDefFormat2` in the builder).
- **GDEF:** `tests/glyph_definitions_test.cpp` reads each part (`gdefTable` in the builder, of `GdefFields`), mark glyph sets by version, each refusal, which glyphs each flag skips in the spec's order; every DejaVu Sans glyph's class against the dump.
- **GPOS's lists:** `tests/layout_table_test.cpp` checks every DejaVu Sans script's kern lookups and each lookup's type, flag and subtable count against the dump; by hand (`layoutTable`, `extensionSubtable` in the builder), features joined, the first script record deciding, `hasScript`, extensions followed, each refusal, and every cut of a table never throwing.
- **Pair lookups:** `tests/pair_lookup_test.cpp` checks both DejaVu Sans kern lookups against the dump, every left glyph it names with every right and every left with each right it names (a pair it omits must give nothing or zeros); by hand (`pairPosFormat1`, `pairPosFormat2` in the builder), each format, every value field with device offsets between, the first matching subtable deciding, an extension, each refusal, every cut never throwing.
- **The kern table:** `tests/kern_table_test.cpp` checks DejaVu Sans's every pair against the dump, each left glyph it names with every right and every left with each right it names; by hand (`kernTable` in the builder, of `KernSubtableFields`), both headers, HarfBuzz's split, each subtable left out, lengths (the last's not read), each refusal, a broken subtable dropped alone, a length hiding a subtable behind it, every cut never throwing.
- **Kerning:** `tests/kerning_test.cpp` reads the dumps' kerning lines back (`FontDump::kernScripts`, `kernLookups`, `glyphClasses`, `kernSubtables`: DejaVu's 20 scripts, 2727 pairs each way, 6250 classes; none in Ahem); kerns one run of every DejaVu pair for `latn`, `cyrl` and an unlisted script against the dump's pairs added up; by hand, each step of the script's choice, lookups adding, `positionsSecond`, marks skipped, a broken GDEF, a broken lookup dropped alone; DejaVu Sans without its GPOS (`tablesOf` copies a font's tables) kerned by its `kern` table, a run of its 2727 pairs (none with a mark) against the dump's values split; each case of GPOS or `kern`; the `kern` table skipping marks but letting one start a pair, its subtables adding; `tests/kern_table_test.cpp` notes state machines and cross-stream subtables.
