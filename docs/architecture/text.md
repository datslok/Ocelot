# Text

Covers: `src/text/`, `src/platform/mapped_file`, `src/platform/system_fonts`, `tools/dump_font.py`, `tools/test_dump_font.py`

Fonts and text: the font parser, its tests' answers. Kerning (GPOS, GDEF, the lists GPOS and GSUB share): `kerning.md`. Shaping and which lookups run: `shaping.md`. Outlines to pixels: `rasterizer.md`. Why our own parser, and how other engines read fonts: `docs/research/FONTS.md`.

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

- **Which subtable:** "if a font has both 16-bit and 32-bit Unicode subtables, the 32-bit encoding should be used": (3, 10), (0, 6), (0, 4), then (3, 1), (0, 3) and the Unicode platform's deprecated encodings, the symbol encoding (3, 0) last. In it, a character up to U+00FF without a glyph is looked up again at U+F000 above it, where symbol fonts (Symbol, Wingdings, Webdings, Marlett) keep theirs, as Windows and HarfBuzz do (the spec's "Non-Standard (Symbol) Fonts"); HarfBuzz's own maps for fonts naming an Arabic code page are not followed. A record counts only when its subtable is format 4 or 12, whatever its encoding usually holds; none gives `NoUsableCmap`. `readCmapSubtable(font, platform, encoding)` reads any one, for tests.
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

## Line metrics (`text/line_metrics.h`)

A line's ascent, descent and height for `line-height: normal`, as browsers on Windows get them (why and sources: `docs/research/PARAGRAPH.md`).

- **`fontLineMetrics(font)`:** font units, typed as DirectWrite's `DWRITE_FONT_METRICS`, by its rule as Wine reimplements it: with USE_TYPO_METRICS (fsSelection bit 7) the typo values (a descender above the baseline is 0); with no OS/2, hhea's ascender and descender and no gap; else the win values (`usWinDescent` read signed, as some fonts store it) and as gap whatever hhea's ascender, descender and gap reach beyond them, never below 0. Wine's casts are kept, so odd fonts read as DirectWrite reads them.
- **`pixelLineMetrics(metrics, unitsPerEm, size)`:** each part scaled by size / unitsPerEm in `float` (Skia) and rounded alone as Blink: ascent and descent floor(x + 0.5), the gap `lroundf`, the line height their sum. Segoe UI at 16 px: 17 + 4 + 0 = 21, as Chrome. Blink keeps fractions for tiny fonts only in canvas.
- **Checked against Windows:** `platform::directWriteLineMetrics(face)` asks DirectWrite itself (the face made from its file, no simulations); `tests/line_metrics_test.cpp` requires every installed face to match field by field, and tests each branch on built fonts and each rounding by hand.
- **Cost:** a few additions a font and size, nothing kept or allocated.

## Font files (`platform/system_fonts.h`, `platform/mapped_file.h`)

The parser reads bytes; `platform/` finds the system's fonts and gives it their bytes, Windows code kept to its `.cpp` files (rules 7, 8). Why mapped, as FreeType and Skia read fonts: `docs/research/FONTS.md`.

- **`listSystemFonts()`:** every installed face as `{path, faceIndex}`, sorted by path then index, each once (rule 10), from DirectWrite's shared factory and system font set (Windows 10 on), which lists file references without making a font object a face; files only, names and styles being the font's own (the user's pick). It holds per-user fonts and those app packages install (Windows Terminal's Cascadia, under `WindowsApps`), which a scan of `C:\Windows\Fonts` misses. Only files the local loader reads: fonts Windows would download first have a remote loader. A variable font's named instances share a file and index, so the list is made unique. Plain data, to cross to a sandboxed page process later (rule 9).
- **Its cost:** made when called, nothing kept. On this machine 170 faces (166 in `C:\Windows\Fonts`, 4 Cascadia) in 20 ms the first time, 6 ms after, in release; the working set grows 0.9 MB, mostly DirectWrite's DLL staying loaded.
- **`MappedFile::open(path)`:** the file mapped whole, read-only, others free to read it too; `bytes()` views it. The OS reads a 4 KB page in when first touched and may drop it again, the pages shared with every program mapping the file, so a font costs only the pages the parser touches. Both handles are closed at once, the view keeping the file alive; unmapped when destroyed, a move handing the mapping on.
- **Errors (`FileError`):** `NotFound` (the file or a folder on its way), `Empty` (Windows maps no file of no bytes), `Unreadable` (anything else: a folder, no permission, locked, a read error). No fallback to reading the file whole (the user's pick): mapping fails only for files no font is.
- **Only local files:** a mapped file whose disk goes away (a network drive) faults when read; system fonts are local, and web fonts will be downloaded into memory.
- **Its tests:** `tests/mapped_file_test.cpp`: every byte over pages, a path past ASCII, a move and a move onto a mapping (a mapped file cannot be emptied, which shows it is still mapped: Windows 10 and 11 delete a mapped file's name and keep the mapping, so deleting would not tell), each error. `tests/system_fonts_test.cpp`: the list sorted, each face once, Arial, Segoe UI and both of Cambria's faces in it; every face on the machine mapped, opened, its cmap, glyph data and kerning read and the glyphs of printable ASCII drawn (the user's pick over every glyph), none refused: 0.25 s in debug.

## Tests

- **Against fontTools:** `tests/font_directory_test.cpp` and `font_header_tables_test.cpp` open Ahem and DejaVu Sans and compare every record and field with their dumps (`tests/font_dump.h` reads them back).
- **Broken files by hand:** `tests/font_builder.h` writes fonts byte by byte (`ByteWriter`, `fontFile`, `collectionFile`, each small table from a few designated fields); a test per refusal above, at both sides of each limit.
- **Never throws:** every cut of Ahem, and 4000 single-byte changes to its directory and small tables, by a fixed sequence; 4000 to its cmap, of which 1396 still read and are looked up.
- **Every code point:** `tests/character_map_test.cpp` reads each format 4 and 12 subtable of both fonts (Ahem's two, DejaVu's four) and checks U+0000 to U+10FFFF against the dump, 0 where it maps nothing; by hand, each lookup path, the preference, each refusal (`format4Subtable`, `format12Subtable`, `cmapTable` in the builder). The shaper's `CharacterMapCache` (`shaping.md`): code points sharing a slot, the symbol encoding, a code point past 21 bits, and every system face's preferred cmap through it as without it, every code point to U+2FFF and every 251st past it, each asked twice, then all again.
- **Every glyph:** `tests/glyph_data_test.cpp` reads each glyph of both fonts and compares its advance, side bearing, contours, points and path with the dump (Ahem's 278, DejaVu's 6253, composites four deep and 5524 matched points among them); by hand (`simpleGlyph`, `compositeGlyph`, `fontWithGlyphs`), each coordinate encoding, each placement and transform, each limit at both sides, each refusal, glyphs cut short at every byte; 4000 changed bytes in Ahem's glyphs and DejaVu's composites. `tests/glyph_outline_test.cpp` checks the segments on outlines written out, `tests/glyph_paths.h` writes paths as the dump does.

## The tests' answers: font dumps

The font tests check our parser against fontTools, which reads fonts for the type industry, as the Unicode tests check against the UCD's own files.

- **The fonts:** Ahem and DejaVu Sans, fetched by checksum into `build/third_party/fonts` (`build.md`); never in the repo.
- **The dump:** `tools/dump_font.py <fontTools folder> <font> <out.txt>` writes what fontTools reads, one fact a line, `<table> <field> <value>`, fields named as the spec names them (hhea's `ascender`, where fontTools says `ascent`). The table directory is `sfnt version 0x00010000 tables 11`, then `table "<tag>" checksum 0x... offset ... length ...` a table, sorted by tag; tags are quoted, since some end in spaces (`"cvt "`).
- **What it holds so far:** the directory, `head`, `hhea`, `maxp` (the maxima only for version 1.0), OS/2 (`sxHeight` and `sCapHeight` from version 2), and every cmap subtable of any format: `cmap-subtable platform 3 encoding 1 format 4`, then `cmap-map 3 1 0041 36` a character, the code in hex, the glyph by number; each glyph's `glyph-metrics 36 advance 1401 lsb 16 contours 2 points 34` and `glyph-path 36 M 0 0 L 10 0 Q 5 5 10 10 Z`, drawn by fontTools' own simple-glyph code from its flattened points, as its composite drawing cannot match points. Kerning: `gpos-kern-script "latn" lookups 14 15`, the tag quoted as table tags are (`"lao "`), the lookups each script's default language system runs for feature `kern`, in LookupList order; `gpos-lookup 14 type 2 flag 0 subtables 1`, an extension's own type in place of 9; `gpos-pair 14 36 57 first 0 0 -76 0 second 0 0 0 0`, each pair the lookup moves, the x and y placement and advance of both glyphs (device tables not read), the first subtable matching the pair deciding, as HarfBuzz (format 1 when its PairSet lists the second glyph, format 2 whenever the first is covered); `gdef-class 120 3`, each glyph GDEF lists; `kern-table version 0`, `kern-subtable 0 coverage 1 format 0` and `kern-pair 0 36 57 -76`. Contextual substitutions, every GSUB lookup's of formats 1 and 2 (format 3 stops the dump, no test font having one): `gsub-context 3 0 type 6 format 2 sets 5` a subtable, `gsub-context-covered 3 0 36 37` its Coverage in order, `gsub-context-class 3 0 input 36 1` a glyph's class in each ClassDef, `gsub-context-rule 3 0 1 backtrack 2 input 1 lookahead records 0:12` each rule of the set at that index. DejaVu Sans: 2727 GPOS pairs, 2727 `kern` pairs, 6250 classes, 13 contextual subtables; 48383 lines, 3.7 MB. Each substep adds the lines it tests.
- **Built, not committed:** `tests/CMakeLists.txt` runs it for each font into `build/third_party/font_dumps/` (`ahem.txt`, `dejavu_sans.txt`), beside the fonts and shared by every build folder, so tests read them by path from the repo; rerun when the script or the font changes. The first line names the font file and fontTools' version, no folder.
- **fontTools from its own folder:** `use_fonttools` puts `build/third_party/fonttools` first on the import path, so `-I` stays on and every machine dumps with the same version.
- **Its tests:** `python -I tools/test_dump_font.py` (also run by `visible_tests.ps1`, after a configure) builds two-glyph fonts with fontTools' `FontBuilder`, each field a distinct value, and checks the lines; kerning on a six-glyph font whose GPOS feaLib compiles (glyph and class pairs in one lookup, an extension skipping marks, GDEF classes) and a kern table written by hand; a chained format 1 subtable feaLib compiles from glyph rules, and a class rule's format 3 stopping the dump; the directory against the file's bytes read with `struct`, not through fontTools.
