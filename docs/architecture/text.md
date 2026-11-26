# Text

Covers: `src/text/`, `tools/dump_font.py`, `tools/test_dump_font.py`

Fonts and text: the font parser, its tests' answers. Why our own parser, and how other engines read fonts: `docs/research/FONTS.md`.

## Opening a font (`text/font.h`)

`openFont(file, index)` gives a `Font` or the `FontError` it was refused with (`text/font_error.h`, `nameOf` for messages). A broken file is an answer, never an exception (rule 9): bytes are read through `base::ByteView`, sliced to each structure's size first (`base.md`).

- **What `Font` holds:** the table directory and the small tables every later read needs, `head`, `hhea`, `maxp` and OS/2 if present (`text/header_tables.h`), fields named as the spec names them. Other tables are found when first asked for, `directory.find(tagOf("glyf"))`.
- **No copy:** `Font` views the file's bytes, which must outlive it; a test's `std::vector`, later a mapped file.
- **Cost:** opening reads 12 bytes, 16 a table and the four small tables: a few hundred bytes, whatever the font's size; one allocation, the records.

## The table directory (`text/table_directory.h`)

`fontCount(file)` is 1 for a font file, `numFonts` for a collection (`ttcf`); `readTableDirectory(file, index)` reads font `index`'s records (OpenType, [otff](https://learn.microsoft.com/en-us/typography/opentype/spec/otff)).

| Refused | When |
|---|---|
| `TooShort` | A header, the collection's offsets or the records reach past the file's end |
| `UnknownFormat` | The first four bytes are not 0x00010000, `true` (old Mac fonts), `OTTO` (CFF) or `ttcf`; a collection's directory that is itself `ttcf` |
| `BadCollection`, `BadTableCount` | No fonts or more than 65536; no tables or more than 4095 (OTS's limits) |
| `FontIndexOutOfRange` | `index` past the fonts the file holds |
| `BadDirectory` | Records not sorted by tag, or a tag twice: the spec asks for sorted, and all 166 faces on Windows are, so `find` searches by halving |
| `TableOutsideFile` | A table's offset and length past the file's end, added in 64 bits |

- **Not read:** the search fields (the spec: compute them, wrong ones are "a potential attack vector") and the checksums, kept but not checked: a wrong one says nothing about whether a table reads correctly.

## The small tables (`text/header_tables.h`)

| Table | Refused (`BadHead`, `BadMaxp`, `BadHhea`) when |
|---|---|
| `head` | Under 54 bytes; magic not 0x5F0F3CF5; `unitsPerEm` outside 16 to 16384; `indexToLocFormat` not 0 or 1 |
| `maxp` | Version not 0.5 (6 bytes, CFF) or 1.0 (32, TrueType), or shorter; `numGlyphs` 0 (glyph 0, `.notdef`, must exist). The maxima of 1.0 read as zero in 0.5 |
| `hhea` | Under 36 bytes; `numberOfHMetrics` 0 or past `numGlyphs` |
| OS/2 | Never refused: under version 0's 78 bytes (old Apple fonts have 68) it reads as absent, since `hhea` has the metrics too. `sxHeight` and `sCapHeight` need version 2 and its 96 bytes |

`maxp`'s maxima are the font's own claims; later steps check glyphs against limits of ours.

## Characters to glyphs (`text/character_map.h`)

`readCharacterMap(font)` gives the `CharacterMap` of the subtable the spec prefers; `glyphFor(codePoint)` its glyph, 0 (`.notdef`) for none. Read when text first needs it, not by `openFont` (OpenType, [cmap](https://learn.microsoft.com/en-us/typography/opentype/spec/cmap)).

- **Which subtable:** "if a font has both 16-bit and 32-bit Unicode subtables, the 32-bit encoding should be used": (3, 10), (0, 6), (0, 4), then (3, 1), (0, 3) and the Unicode platform's deprecated encodings, the symbol encoding (3, 0) last, looked up as is. A record counts only when its subtable is format 4 or 12, whatever its encoding usually holds; none gives `NoUsableCmap`. `readCmapSubtable(font, platform, encoding)` reads any one, for tests.
- **Checked whole once (the user's pick over checking along each lookup), `BadCmap` when broken:** every record's subtable inside the table; each subtable inside its own `length`. Format 4: an even, non-zero `segCountX2`; segments sorted and apart, each start at most its end, the last ending at 0xFFFF; each `idRangeOffset` reaching only glyphs inside the subtable. Format 12: groups sorted and apart, each start at most its end, which is at most U+10FFFF. All 279 format 4 and 56 format 12 subtables on Windows keep these.
- **Format 4's lookup:** a binary search for "the first endCode that is greater than or equal to" the code; then `idDelta` added modulo 65536, or through `idRangeOffset` from the entry's own address, `idDelta` added unless the glyph read is 0. Past U+FFFF, no glyph.
- **Format 12's lookup:** a binary search for the first group ending at or past the code; its start glyph plus the distance, in 64 bits.
- **A glyph past `numGlyphs` is 0:** later tables are read by glyph number.
- **Cost:** a view of the subtable, no copy; reading checks each segment or group once; a lookup is a binary search, about 10 reads for Latin fonts. In release, all four DejaVu Sans subtables at every code point (4.5 million lookups) take 0.13 s with the test's own map.

## Glyphs (`text/glyph_data.h`, `text/glyph_outline.h`)

`GlyphData::read(font)` checks `loca` holds `numGlyphs + 1` offsets and `hmtx` its advances and bearings (`BadLoca`, `BadHmtx`; all 168 faces with `glyf` on Windows have both whole). `outline(glyph, out)` fills a `GlyphOutline` the caller keeps: points (x, y in font units as `float`, on or off the curve) and each contour's last point, every component flattened in. `metrics(glyph)` gives the advance and side bearing, later glyphs sharing the last advance.

- **Each glyph checked when read,** not the whole `glyf` (0.6 to 0.8 MB a font, of which text draws tens of glyphs): a broken one is `BadGlyph` alone and `out` is left empty; the rest of the font reads. A glyph past `numGlyphs` is the caller's bug and throws.
- **Simple glyphs** (`text/simple_glyph.h`): contour ends strictly increasing; instructions skipped, not run (no hinting); the flags walked twice, once to find where the y deltas start and that both arrays fit, once to read them, so no flag is stored. A repeat past the points is refused, as OTS does.
- **Composites:** each component appended, transformed (one scale, x and y scales, or a 2 by 2: x' = xscale x + scale10 y, y' = scale01 x + yscale y), then moved by its offset (transformed only with `SCALED_COMPONENT_OFFSET`, as fontTools and Microsoft) or so its point lands on the composite's point so far, matched after the transform; point numbers count from the composite's own first point. Not read: `ROUND_XY_TO_GRID` and the instructions (hinting), `USE_MY_METRICS` (`hmtx` has the advance).
- **Limits:** 64 components an outline, nested ones counted, which bounds the nesting too and ends a glyph naming itself; 65535 points flattened. Past either, `GlyphTooComplex`.
- **Segments:** `appendSegments(outline, segments)` gives moves, lines, quadratic curves and closes: a contour starts at its first on-curve point (of only off-curve points, midway between the last and the first), two off-curve points in a row have one on the curve midway, the closing line is left to Close; as fontTools draws contours, so its drawings check ours.
- **Cost:** no allocation once the caller's vectors have grown; a glyph's bytes read once to learn its layout and once to decode. Reading and drawing all 6253 DejaVu Sans glyphs as text to compare takes 0.07 s in release.

## Coverage, classes and GDEF (`text/coverage.h`, `text/class_def.h`, `text/glyph_classes.h`)

The tables GPOS's lookups share ([common tables](https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2)), each read from the offset to it and checked whole once (the user's pick, as cmap), so a lookup is a binary search with nothing left to check. Kerning's plan and Windows measured: `docs/research/KERNING.md`.

- **`Coverage`:** `indexOf(glyph)` gives its Coverage Index or nothing; `size()` how many it covers. Format 1 glyphs strictly increasing; format 2 ranges sorted, apart, each start at most its end and each `startCoverageIndex` the count before it, so indices run from 0 without gaps. Else `BadCoverage`.
- **`ClassDef`:** `classOf(glyph)`, 0 for any not listed; one made by default lists none. Format 1 its array inside the table; format 2 ranges as Coverage's. Else `BadClassDef`.
- **`readGlyphClasses(font)`:** GDEF's glyph class definition (`GlyphClass`: base 1, ligature 2, mark 3, component 4), one listing none without GDEF or with a null offset; a header under version 1.0's 12 bytes or a major version but 1 is `BadGdef`.
- **Cost:** views, no copy; reading checks each entry once; a lookup is a binary search over the entries.

## GPOS's lists (`text/layout_table.h`)

`readGpos(font)` gives a `LayoutTable`, the lists GPOS and later GSUB share: scripts to language systems to features, features to lookups ([common tables](https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2)). `MissingTable` without GPOS. `LayoutTable::read(table, extensionType)` takes the Extension type, 9 in GPOS, 7 in GSUB.

- **Checked when read, `BadLayoutTable` when broken:** the header (major version 1, any minor), each list's records inside the table, each Script table's 4-byte header, each default language system's feature indices inside the FeatureList, each feature's lookup indices inside the LookupList. A null list offset is an empty list, as HarfBuzz. Other language systems are not read yet, so not checked.
- **`lookupIndices(script, feature)`:** the lookups the script's default language system runs for the feature, every feature of that tag joined, sorted and each once: LookupList order, the order lookups run in. The first record of a script's tag decides, by a linear search (a few dozen records). None for a script not listed or without a default language system; `Kerning` (5d) picks `latn`, else `DFLT`.
- **`lookup(index)`, `BadLookup` when broken:** a `Lookup` of type, flag (`lookupFlag::ignoreMarks` and the rest), mark filtering set and subtables, each a view from its start to the table's end for its type's reader to check. Its header, offsets and the mark filtering set its flag promises must lie inside. An Extension's subtables are followed: format 1, not itself an extension, one type for all, its 32-bit offset inside; the lookup reads as that type. Checked when asked, so a broken lookup is dropped alone (the user's pick); an index past `lookupCount()` is the caller's bug and throws.
- **Cost:** reading checks each script's default language system and each feature once, a few hundred bytes; `lookupIndices` allocates its one vector; `lookup` one vector of subtables.

## Pair lookups (`text/pair_lookup.h`)

`PairLookup::read(lookup)` reads a GPOS type 2 lookup ([pair adjustment](https://learn.microsoft.com/en-us/typography/opentype/spec/gpos#lookup-type-2-subtable-pair-adjustment-positioning)), an extension's already followed; any other type is the caller's bug and throws. Each `PairSubtable` is checked whole when read; the first broken one refuses the lookup with its error (`BadLookup`, `BadCoverage`, `BadClassDef`), so kerning drops that lookup alone.

- **`adjustment(left, right)`:** a `PairAdjustment` (a `ValueRecord` of x and y placement and advance for each glyph, 32-bit so lookups add) from the first subtable that matches, or nothing. Device tables are skipped. `positionsSecond` when valueFormat2 names any field, as HarfBuzz, which then starts the next pair after the second glyph.
- **Format 1:** the left glyph's PairSet by its Coverage Index, a binary search there for the right; matches only a listed right glyph. Checked: one PairSet for each covered glyph, each inside, its second glyphs strictly increasing.
- **Format 2:** a covered left glyph matches any right, unlisted glyphs being class 0; the cell `class1 × class2Count + class2`. A class past the matrix matches nothing, as HarfBuzz, so the next subtable is asked. Checked: both ClassDefs, the matrix inside.
- **Refused in both:** a format but 1 or 2, value format bits the spec reserves (above `0x00FF`), a null Coverage or ClassDef offset (the spec gives none; HarfBuzz reads one as empty).
- **Cost:** views, no copy; a pair is a Coverage search, then a PairSet search or two class searches. DejaVu's two lookups over 3 million pairs take 0.13 s in release, dump reading included.

## Tests

- **Against fontTools:** `tests/font_directory_test.cpp` and `font_header_tables_test.cpp` open Ahem and DejaVu Sans and compare every record and field with their dumps (`tests/font_dump.h` reads them back).
- **Broken files by hand:** `tests/font_builder.h` writes fonts byte by byte (`ByteWriter`, `fontFile`, `collectionFile`, each small table from a few designated fields); a test per refusal above, at both sides of each limit.
- **Never throws:** every cut of Ahem, and 4000 single-byte changes to its directory and small tables, by a fixed sequence; 4000 to its cmap, of which 1396 still read and are looked up.
- **Every code point:** `tests/character_map_test.cpp` reads each format 4 and 12 subtable of both fonts (Ahem's two, DejaVu's four) and checks U+0000 to U+10FFFF against the dump, 0 where it maps nothing; by hand, each lookup path, the preference, each refusal (`format4Subtable`, `format12Subtable`, `cmapTable` in the builder).
- **Every glyph:** `tests/glyph_data_test.cpp` reads each glyph of both fonts and compares its advance, side bearing, contours, points and path with the dump (Ahem's 278, DejaVu's 6253, composites four deep and 5524 matched points among them); by hand (`simpleGlyph`, `compositeGlyph`, `fontWithGlyphs`), each coordinate encoding, each placement and transform, each limit at both sides, each refusal, glyphs cut short at every byte; 4000 changed bytes in Ahem's glyphs and DejaVu's composites. `tests/glyph_outline_test.cpp` checks the segments on outlines written out, `tests/glyph_paths.h` writes paths as the dump does.

- **Coverage and classes:** `tests/coverage_test.cpp` and `class_def_test.cpp` check each format's lookups at both sides of each range and glyph 65535, each refusal, every cut of a table (`coverageFormat1`, `classDefFormat2`, `gdefTable` in the builder); every DejaVu Sans glyph's GDEF class against the dump.
- **GPOS's lists:** `tests/layout_table_test.cpp` checks every DejaVu Sans script's kern lookups and each lookup's type, flag and subtable count against the dump; by hand (`layoutTable`, `extensionSubtable` in the builder), features joined, the first script record deciding, extensions followed, each refusal, and every cut of a table never throwing.
- **Pair lookups:** `tests/pair_lookup_test.cpp` checks both DejaVu Sans kern lookups against the dump, every left glyph it names with every right and every left with each right it names (a pair it omits must give nothing or zeros); by hand (`pairPosFormat1`, `pairPosFormat2` in the builder), each format, every value field with device offsets between, the first matching subtable deciding, an extension, each refusal, every cut never throwing.
- **Kerning:** `tests/kerning_test.cpp` so far reads the dumps' kerning lines back (`FontDump::kernScripts`, `kernLookups`, `glyphClasses`, `kernSubtables`): DejaVu's 20 scripts, 2727 pairs each way, 6250 classes; none in Ahem.

## The tests' answers: font dumps

The font tests check our parser against fontTools, which reads fonts for the type industry, as the Unicode tests check against the UCD's own files.

- **The fonts:** Ahem and DejaVu Sans, fetched by checksum into `build/third_party/fonts` (`build.md`); never in the repo.
- **The dump:** `tools/dump_font.py <fontTools folder> <font> <out.txt>` writes what fontTools reads, one fact a line, `<table> <field> <value>`, fields named as the spec names them (hhea's `ascender`, where fontTools says `ascent`). The table directory is `sfnt version 0x00010000 tables 11`, then `table "<tag>" checksum 0x... offset ... length ...` a table, sorted by tag; tags are quoted, since some end in spaces (`"cvt "`).
- **What it holds so far:** the directory, `head`, `hhea`, `maxp` (the maxima only for version 1.0), OS/2 (`sxHeight` and `sCapHeight` from version 2), and every cmap subtable of any format: `cmap-subtable platform 3 encoding 1 format 4`, then `cmap-map 3 1 0041 36` a character, the code in hex, the glyph by number; each glyph's `glyph-metrics 36 advance 1401 lsb 16 contours 2 points 34` and `glyph-path 36 M 0 0 L 10 0 Q 5 5 10 10 Z`, drawn by fontTools' own simple-glyph code from its flattened points, as its composite drawing cannot match points. Kerning: `gpos-kern-script "latn" lookups 14 15`, the tag quoted as table tags are (`"lao "`), the lookups each script's default language system runs for feature `kern`, in LookupList order; `gpos-lookup 14 type 2 flag 0 subtables 1`, an extension's own type in place of 9; `gpos-pair 14 36 57 first 0 0 -76 0 second 0 0 0 0`, each pair the lookup moves, the x and y placement and advance of both glyphs (device tables not read), the first subtable matching the pair deciding, as HarfBuzz (format 1 when its PairSet lists the second glyph, format 2 whenever the first is covered); `gdef-class 120 3`, each glyph GDEF lists; `kern-table version 0`, `kern-subtable 0 coverage 1 format 0` and `kern-pair 0 36 57 -76`. DejaVu Sans: 2727 GPOS pairs, 2727 `kern` pairs, 6250 classes; 47093 lines, 3.7 MB. Each substep adds the lines it tests.
- **Built, not committed:** `tests/CMakeLists.txt` runs it for each font into `build/third_party/font_dumps/` (`ahem.txt`, `dejavu_sans.txt`), beside the fonts and shared by every build folder, so tests read them by path from the repo; rerun when the script or the font changes. The first line names the font file and fontTools' version, no folder.
- **fontTools from its own folder:** `use_fonttools` puts `build/third_party/fonttools` first on the import path, so `-I` stays on and every machine dumps with the same version.
- **Its tests:** `python -I tools/test_dump_font.py` (also run by `visible_tests.ps1`, after a configure) builds two-glyph fonts with fontTools' `FontBuilder`, each field a distinct value, and checks the lines; kerning on a six-glyph font whose GPOS feaLib compiles (glyph and class pairs in one lookup, an extension skipping marks, GDEF classes) and a kern table written by hand; the directory against the file's bytes read with `struct`, not through fontTools.
