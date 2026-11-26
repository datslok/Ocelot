# Text

Covers: `tools/dump_font.py`, `tools/test_dump_font.py`

Fonts and text: the font parser, its tests' answers. Why our own parser, and how other engines read fonts: `docs/research/FONTS.md`. The parser itself arrives in the roadmap's next substeps.

## The tests' answers: font dumps

The font tests check our parser against fontTools, which reads fonts for the type industry, as the Unicode tests check against the UCD's own files.

- **The fonts:** Ahem and DejaVu Sans, fetched by checksum into `build/third_party/fonts` (`build.md`); never in the repo.
- **The dump:** `tools/dump_font.py <fontTools folder> <font> <out.txt>` writes what fontTools reads, one fact a line, `<table> <field> <value>`, fields named as the spec names them (hhea's `ascender`, where fontTools says `ascent`). The table directory is `sfnt version 0x00010000 tables 11`, then `table "<tag>" checksum 0x... offset ... length ...` a table, sorted by tag; tags are quoted, since some end in spaces (`"cvt "`).
- **What it holds so far:** the directory, `head`, `hhea`, `maxp` (the maxima only for version 1.0), OS/2 (`sxHeight` and `sCapHeight` from version 2). Each substep adds the lines it tests.
- **Built, not committed:** `tests/CMakeLists.txt` runs it for each font into `build/<preset>/generated/fonts/` (`ahem.txt`, `dejavu_sans.txt`), rerun when the script or the font changes. The first line names the font file and fontTools' version, no folder.
- **fontTools from its own folder:** `use_fonttools` puts `build/third_party/fonttools` first on the import path, so `-I` stays on and every machine dumps with the same version.
- **Its tests:** `python -I tools/test_dump_font.py` (also run by `visible_tests.ps1`, after a configure) builds two-glyph fonts with fontTools' `FontBuilder`, each field a distinct value, and checks the lines; the directory against the file's bytes read with `struct`, not through fontTools.
