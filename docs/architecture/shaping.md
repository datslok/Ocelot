# Shaping

Covers: `tests/harfbuzz_shaper`

Turning a run of text into positioned glyphs. The plan, what CSS asks and what HarfBuzz does: `docs/research/SHAPING.md`. Kerning's tables: `kerning.md`.

## The tests' oracle (`tests/harfbuzz_shaper.h`)

HarfBuzz 15.2.0, built from its one-file source as the library `harfbuzz` that only `tests` links (`build.md`, `third_party/`); the engine never includes it.

- **`shapeWithHarfBuzz(fontBytes, faceIndex, text, features)`:** a UTF-16 run shaped as left-to-right Latin in English, set rather than guessed so HarfBuzz picks the script `Kerning::read` picks. Each `HarfBuzzGlyph` holds the glyph, its cluster (the UTF-16 index it came from) and its advance and offsets in font units: a new HarfBuzz font's scale is its units per em.
- **`kerningOnly`, the default features:** every feature HarfBuzz's default shaper turns on for horizontal text, turned off but `kern`, as `hb-shape --features` writes them. Each later piece of shaping turns its features back on. Normalization and hiding default-ignorables have no feature to turn off, so tests keep to text those leave alone.
- **Its own tests** (`tests/harfbuzz_shaper_test.cpp`): Ahem's advances, clusters counting a pair of surrogates as two, DejaVu Sans' A and V kerned as our `Kerning` kerns them, and `fi` kept as two glyphs by `kerningOnly` but joined by HarfBuzz's defaults.
