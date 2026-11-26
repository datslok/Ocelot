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

## Tests

- **Against fontTools:** `tests/font_directory_test.cpp` and `font_header_tables_test.cpp` open Ahem and DejaVu Sans and compare every record and field with their dumps (`tests/font_dump.h` reads them back).
- **Broken files by hand:** `tests/font_builder.h` writes fonts byte by byte (`ByteWriter`, `fontFile`, `collectionFile`, each small table from a few designated fields); a test per refusal above, at both sides of each limit.
- **Never throws:** every cut of Ahem, and 4000 single-byte changes to its directory and small tables, by a fixed sequence.

## The tests' answers: font dumps

The font tests check our parser against fontTools, which reads fonts for the type industry, as the Unicode tests check against the UCD's own files.

- **The fonts:** Ahem and DejaVu Sans, fetched by checksum into `build/third_party/fonts` (`build.md`); never in the repo.
- **The dump:** `tools/dump_font.py <fontTools folder> <font> <out.txt>` writes what fontTools reads, one fact a line, `<table> <field> <value>`, fields named as the spec names them (hhea's `ascender`, where fontTools says `ascent`). The table directory is `sfnt version 0x00010000 tables 11`, then `table "<tag>" checksum 0x... offset ... length ...` a table, sorted by tag; tags are quoted, since some end in spaces (`"cvt "`).
- **What it holds so far:** the directory, `head`, `hhea`, `maxp` (the maxima only for version 1.0), OS/2 (`sxHeight` and `sCapHeight` from version 2). Each substep adds the lines it tests.
- **Built, not committed:** `tests/CMakeLists.txt` runs it for each font into `build/third_party/font_dumps/` (`ahem.txt`, `dejavu_sans.txt`), beside the fonts and shared by every build folder, so tests read them by path from the repo; rerun when the script or the font changes. The first line names the font file and fontTools' version, no folder.
- **fontTools from its own folder:** `use_fonttools` puts `build/third_party/fonttools` first on the import path, so `-I` stays on and every machine dumps with the same version.
- **Its tests:** `python -I tools/test_dump_font.py` (also run by `visible_tests.ps1`, after a configure) builds two-glyph fonts with fontTools' `FontBuilder`, each field a distinct value, and checks the lines; the directory against the file's bytes read with `struct`, not through fontTools.
