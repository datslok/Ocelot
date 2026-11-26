# Shaping

Covers: `src/text/shaper`, `tests/harfbuzz_shaper`, `tests/shaper_test.cpp`

Turning a run of text into positioned glyphs. The plan, what CSS asks and what HarfBuzz does: `docs/research/SHAPING.md`. Kerning's tables: `kerning.md`.

## The shaper (`text/shaper.h`)

- **`Shaper::read(font, script)`:** the font's preferred cmap, its glyph data and its `Kerning` for the script (`kerning.md`), read once; it views the font file's bytes, which must outlive it. A font without a cmap or glyph data we read (CFF, for now) is refused with its `FontError`.
- **`shape(run, out)`:** a left-to-right UTF-16 run into `out`, cleared first. One `ShapedGlyph` a code point: its glyph from cmap (a surrogate alone as U+FFFD, as HarfBuzz replaces it), its cluster the UTF-16 index it starts at, its advance hmtx's. Then the run is kerned: each `ValueRecord`'s x advance added to the advance, its x and y placements to the offsets; its y advance dropped, as nothing horizontal moves the pen down.
- **Font units throughout;** the caller scales. A run past 2^32 code units throws `std::length_error`, as clusters are 32 bits.
- **Cost:** one cmap search, one hmtx read and the kerning lookups a glyph, growing with the run, never the page. The glyph numbers and adjustments kerning needs are kept in the shaper between runs, so after the first runs shaping allocates nothing; the caller reuses `out` the same way. A shaper is not shared between threads.
- **Not yet** (`ROADMAP.md`, Latin shaping): substitutions (ligatures), marks' advances zeroed and their placement, HarfBuzz's space fallbacks, a word cache.

## Its tests (`tests/shaper_test.cpp`)

- **Each case alone:** an empty run, glyphs and clusters in Ahem with the list replaced, a pair of surrogates as one glyph, lone surrogates as U+FFFD, kerning by GPOS (DejaVu Sans' AV), by the `kern` table (DejaVu Sans without its GPOS: an x offset), x and y placements on a hand-built font, a font without cmap refused.
- **Against HarfBuzz:** ten texts (letters, the pairs fonts kern most, digits, punctuation, surrogate pairs, lone surrogates, nothing), only ASCII besides, since HarfBuzz decomposes accented letters a font lacks. Every glyph must match in Ahem, DejaVu Sans, DejaVu Sans without GPOS and every face on the machine (170 here).
- **Known differences** (`knownDifferent`): faces that differ until the roadmap piece closing the gap, each with its reason; a listed face that matches fails too, so the list only shrinks. Now Ebrima's two faces, whose GDEF makes the grave accent a mark that HarfBuzz zeroes (piece 2).

## The tests' oracle (`tests/harfbuzz_shaper.h`)

HarfBuzz 15.2.0, built from its one-file source as the library `harfbuzz` that only `tests` links (`build.md`, `third_party/`); the engine never includes it.

- **`shapeWithHarfBuzz(fontBytes, faceIndex, text, features)`:** a UTF-16 run shaped as left-to-right Latin in English, set rather than guessed so HarfBuzz picks the script `Kerning::read` picks. Each `HarfBuzzGlyph` holds the glyph, its cluster (the UTF-16 index it came from) and its advance and offsets in font units: a new HarfBuzz font's scale is its units per em.
- **`kerningOnly`, the default features:** every feature HarfBuzz's default shaper turns on for horizontal text, turned off but `kern`, as `hb-shape --features` writes them. Each later piece of shaping turns its features back on. Normalization and hiding default-ignorables have no feature to turn off, so tests keep to text those leave alone.
- **Its own tests** (`tests/harfbuzz_shaper_test.cpp`): Ahem's advances, clusters counting a pair of surrogates as two, DejaVu Sans' A and V kerned as our `Kerning` kerns them, and `fi` kept as two glyphs by `kerningOnly` but joined by HarfBuzz's defaults.
