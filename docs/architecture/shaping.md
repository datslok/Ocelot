# Shaping

Covers: `src/text/shaper`, `src/text/grapheme_clusters`, `tests/harfbuzz_shaper`, `tests/shaper_test.cpp`

Turning a run of text into positioned glyphs. The plan, what CSS asks and what HarfBuzz does: `docs/research/SHAPING.md`. Kerning's tables: `kerning.md`.

## The shaper (`text/shaper.h`)

- **`Shaper::read(font, script)`:** the font's preferred cmap, its glyph data and its `Kerning` for the script (`kerning.md`), read once; it views the font file's bytes, which must outlive it. A font without a cmap or glyph data we read (CFF, for now) is refused with its `FontError`.
- **`shape(run, out)`:** a left-to-right UTF-16 run into `out`, cleared first. One `ShapedGlyph` a code point: its glyph from cmap (a surrogate alone as U+FFFD, as HarfBuzz replaces it), its cluster the UTF-16 index where its grapheme cluster starts, its advance hmtx's. Then the run is kerned: each `ValueRecord`'s x advance added to the advance, its x and y placements to the offsets; its y advance dropped, as nothing horizontal moves the pen down. Last, default-ignorables are hidden.
- **Grapheme clusters** (`text/grapheme_clusters.h`, `continuesCluster`): as HarfBuzz forms them, a mark (Mn, Mc, Me), ZWJ and an Extended_Pictographic right after it, an emoji modifier, the second regional indicator of a pair, U+FF9E, U+FF9F and tags join the cluster before; never ASCII, a letter but Lm, or Zs. One General_Category read a character past ASCII.
- **Characters the font lacks,** HarfBuzz's fallbacks in its order: U+2000 and U+2001 as U+2002 and U+2003, their canonical decompositions; a space with a fallback (every Zs but U+1680) as the font's U+0020 glyph, its advance by its kind (a fraction of the em, rounded; 4/18 em, truncated; a digit's or full stop's advance; half the space's); U+2011 as U+2010. Else `.notdef`, and so for every space when the font has no U+0020. The numbers and sources: `SHAPING.md`.
- **Default-ignorables** (`unicode::isDefaultIgnorableCodePoint`, but the four Hangul fillers and U+1BCA0..1BCA3 HarfBuzz draws): no pair takes one as its second glyph (`GlyphToKern`, `kerning.md`), so A, U+200B, V kerns as AV; after kerning each keeps no advance or x offset and is drawn as the font's space glyph, or left out when there is none, leading ones giving their cluster to the first cluster kept, whole.
- **Font units throughout;** the caller scales. A run past 2^32 code units throws `std::length_error`, as clusters are 32 bits.
- **Cost:** one cmap search, one default-ignorable lookup (a trie read), one hmtx read and the kerning lookups a glyph; a missing space a few more cmap searches; growing with the run, never the page. The glyph numbers and adjustments kerning needs are kept in the shaper between runs, so after the first runs shaping allocates nothing; the caller reuses `out` the same way. A shaper is not shared between threads.
- **Not yet** (`ROADMAP.md`, Latin shaping): substitutions (ligatures), marks' advances zeroed and their placement, variation sequences (cmap format 14), a word cache.

## Its tests (`tests/shaper_test.cpp`)

- **Each case alone:** an empty run, glyphs and clusters in Ahem with the list replaced, a pair of surrogates as one glyph, lone surrogates as U+FFFD, Ahem's missing U+2000 and U+205F, ZWJ, CGJ and a variation selector hidden in DejaVu Sans, a font without a space glyph, kerning by GPOS (DejaVu Sans' AV), by the `kern` table (DejaVu Sans without its GPOS: an x offset), x and y placements on a hand-built font, a font without cmap refused.
- **Against HarfBuzz:** fifteen texts (letters, the pairs fonts kern most, digits, punctuation, surrogate pairs, lone surrogates, nothing, every fallback space, U+2011, default-ignorables alone and inside a kerned pair, the ones HarfBuzz draws). No other letters past ASCII, since HarfBuzz decomposes accented letters a font lacks, and no default-ignorable HarfBuzz merges into the cluster before. Every glyph must match in Ahem, DejaVu Sans, DejaVu Sans without GPOS and every face on the machine (170 here).
- **Clusters against HarfBuzz:** four texts of grapheme clusters (marks after letters HarfBuzz cannot compose, ZWJ sequences, an emoji modifier, flags, tags, a Katakana sound mark, marks at the start and after a default-ignorable or ZWJ), compared by glyph count and clusters alone until marks' advances are zeroed, in the test fonts and every face. No variation selector: Segoe UI Emoji's format 14 cmap makes a sequence one glyph.
- **Known differences** (`knownDifferent`): faces that differ until the roadmap piece closing the gap, each with its reason; a listed face that matches fails too, so the list only shrinks. Now Ebrima's two faces, whose GDEF makes the grave accent a mark that HarfBuzz zeroes (piece 2).

## The tests' oracle (`tests/harfbuzz_shaper.h`)

HarfBuzz 15.2.0, built from its one-file source as the library `harfbuzz` that only `tests` links (`build.md`, `third_party/`); the engine never includes it.

- **`shapeWithHarfBuzz(fontBytes, faceIndex, text, features)`:** a UTF-16 run shaped as left-to-right Latin in English, set rather than guessed so HarfBuzz picks the script `Kerning::read` picks. Each `HarfBuzzGlyph` holds the glyph, its cluster (the UTF-16 index it came from) and its advance and offsets in font units: a new HarfBuzz font's scale is its units per em.
- **`kerningOnly`, the default features:** every feature HarfBuzz's default shaper turns on for horizontal text, turned off but `kern`, as `hb-shape --features` writes them. Each later piece of shaping turns its features back on. Normalization has no feature to turn off, so tests keep to text those leave alone.
- **Its own tests** (`tests/harfbuzz_shaper_test.cpp`): Ahem's advances, clusters counting a pair of surrogates as two, DejaVu Sans' A and V kerned as our `Kerning` kerns them, and `fi` kept as two glyphs by `kerningOnly` but joined by HarfBuzz's defaults.
