# Shaping

Covers: `src/text/shaper`, `src/text/shaping_glyph.h`, `src/text/grapheme_clusters`, `src/text/lookup_plan`, `tests/lookup_plan_test.cpp`, `tests/harfbuzz_shaper`, `tests/shaper_comparison`, `tests/shaper_test.cpp`, `tests/mark_zeroing_test.cpp`

Turning a run of text into positioned glyphs. The plan, what CSS asks and what HarfBuzz does: `docs/research/SHAPING.md`. Kerning's tables: `kerning.md`.

## The shaper (`text/shaper.h`)

- **`Shaper::read(font, script, language)`:** the font's preferred cmap, its glyph data and its `Kerning` for the script and OpenType language tag (0 for none; `kerning.md`), read once; it views the font file's bytes, which must outlive it. A font without a cmap or glyph data we read (CFF, for now) is refused with its `FontError`.
- **`shape(run, out)`:** a left-to-right UTF-16 run into `out`, cleared first. One `ShapingGlyph` a code point (HarfBuzz's `hb_glyph_info_t`): its glyph from cmap (a surrogate alone as U+FFFD, as HarfBuzz replaces it), its cluster the UTF-16 index where its grapheme cluster starts, its character, its class, whether it is a default-ignorable or a fallback space. Advances are read once the glyphs are chosen, as HarfBuzz after substitution: hmtx's, or a fallback space's by its kind; each glyph then goes to `out` as a `ShapedGlyph`. Then the run is kerned: each `ValueRecord`'s x advance added to the advance, its x and y placements to the offsets; its y advance dropped, as nothing horizontal moves the pen down. Then marks' advances are zeroed; last, default-ignorables are hidden.
- **Grapheme clusters** (`text/grapheme_clusters.h`, `continuesCluster`): as HarfBuzz forms them, a mark (Mn, Mc, Me), ZWJ and an Extended_Pictographic right after it, an emoji modifier, the second regional indicator of a pair, U+FF9E, U+FF9F and tags join the cluster before; never ASCII, a letter but Lm, or Zs. One General_Category read a character past ASCII.
- **Glyph classes,** which lookups skip by and zeroing reads (`ShapingGlyph::properties`): GDEF's when it has a glyph class definition, else each character's, as HarfBuzz: Mn and not default-ignorable a mark, the rest base glyphs (`synthesizedProperties`, `kerning.md`).
- **Marks zeroed** after kerning, as HarfBuzz's default shaper: each mark keeps no advance; without GPOS to place it, its x offset first moves back by the advance it had, so it stays where it was drawn. Not when the `kern` table kerns and has a state machine, which HarfBuzz leaves marks to; no offset moved beside a cross-stream `kern` subtable (`Kerning::zeroesMarks`, `shiftsZeroedMarks`).
- **Characters the font lacks,** HarfBuzz's fallbacks in its order: U+2000 and U+2001 as U+2002 and U+2003, their canonical decompositions; a space with a fallback (every Zs but U+1680) as the font's U+0020 glyph, its advance by its kind (a fraction of the em, rounded; 4/18 em, truncated; a digit's or full stop's advance; half the space's); U+2011 as U+2010. Else `.notdef`, and so for every space when the font has no U+0020. The numbers and sources: `SHAPING.md`.
- **Default-ignorables** (`unicode::isDefaultIgnorableCodePoint`, but the four Hangul fillers and U+1BCA0..1BCA3 HarfBuzz draws): no pair takes one as its second glyph (`ShapingGlyph::defaultIgnorable`, `kerning.md`), so A, U+200B, V kerns as AV; after kerning each keeps no advance or x offset and is drawn as the font's space glyph, or left out when there is none, leading ones giving their cluster to the first cluster kept, whole.
- **Font units throughout;** the caller scales. A run past 2^32 code units throws `std::length_error`, as clusters are 32 bits.
- **Cost:** one cmap search, one default-ignorable lookup and one General_Category or GDEF class lookup (trie reads, a class search), one hmtx read and the kerning lookups a glyph; a missing space a few more cmap searches; growing with the run, never the page. The glyph records and adjustments are kept in the shaper between runs, so after the first runs shaping allocates nothing; the caller reuses `out` the same way. A shaper is not shared between threads.
- **Not yet** (`ROADMAP.md`, Latin shaping): substitutions (ligatures), marks' placement (GPOS `mark`, HarfBuzz's fallback without GPOS), variation sequences (cmap format 14), a word cache.

## Which lookups run (`text/lookup_plan.h`)

`planLookups(table, kind, script, language, features)` gives a `LookupPlan` as HarfBuzz's map builds one (`hb_ot_map_builder_t::compile`); `docs/research/SHAPING.md` has the sources.

- **The language system:** the chosen script's for the language (`LayoutTable::languageSystem`, `kerning.md`); each `PlannedFeature`'s first entry there, recorded in `foundFeatures` (`hasFeature(tag)`).
- **Stages:** GSUB runs in the stages the features name (`gsubStage`), GPOS in one. Within a stage every found feature's lookups are joined, sorted and each kept once, so the font's LookupList order decides; a lookup in two stages runs in both.
- **The required feature:** its lookups run in the stage of the asked feature of its tag, else the first.
- **`latinSubstitutionFeatures`:** `rvrn` alone in stage 0, then `ltra`, `ltrm`, `ccmp`, `locl`, `rlig`, `liga`, `clig`: HarfBuzz's default shaper's for left-to-right text that CSS asks always on, `calt` and `rclt` waiting for contextual lookups (piece 4). HarfBuzz's automatic fractions (`frac`, `numr`, `dnom` around U+2044) are not CSS's and are left out.
- **Cost:** a few vectors of lookup indices once per font and script; nothing per run.
- **Tests** (`tests/lookup_plan_test.cpp`): stages sorted and merged, GPOS's one stage, the required feature's stage, the script and language chosen; then the lookups of GSUB (these features, English) and GPOS (`kern`) against HarfBuzz's own plan (`lookupsWithHarfBuzz`) in the test fonts, a hand-built Romanian language system, and every face on the machine.

## Its tests (`tests/shaper_test.cpp`)

- **Each case alone:** an empty run, glyphs and clusters in Ahem with the list replaced, a pair of surrogates as one glyph, lone surrogates as U+FFFD, Ahem's missing U+2000 and U+205F, ZWJ, CGJ and a variation selector hidden in DejaVu Sans, a font without a space glyph, kerning by GPOS (DejaVu Sans' AV), by the `kern` table (DejaVu Sans without its GPOS: an x offset), x and y placements on a hand-built font, a font without cmap refused.
- **Against HarfBuzz:** fifteen texts (letters, the pairs fonts kern most, digits, punctuation, surrogate pairs, lone surrogates, nothing, every fallback space, U+2011, default-ignorables alone and inside a kerned pair, the ones HarfBuzz draws). No other letters past ASCII, since HarfBuzz decomposes accented letters a font lacks, and no default-ignorable HarfBuzz merges into the cluster before. Every glyph must match in Ahem, DejaVu Sans, DejaVu Sans without GPOS and every face on the machine (170 here).
- **Clusters against HarfBuzz:** four texts of grapheme clusters (marks after letters HarfBuzz cannot compose, ZWJ sequences, an emoji modifier, flags, tags, a Katakana sound mark, marks at the start and after a default-ignorable or ZWJ), every glyph compared, in the test fonts and every face; offsets left out for a font without GPOS (`Offsets::Skipped`), whose marks HarfBuzz's fallback places, until piece 5. No variation selector: Segoe UI Emoji's format 14 cmap makes a sequence one glyph.
- **Known differences** (`knownDifferent`): faces that differ until the roadmap piece closing the gap, each with its reason; a listed face that matches fails too, so the list only shrinks. Now SimSun: GDEF but no GPOS, so HarfBuzz's fallback zeroes U+0301's `.notdef` as an Mn character where GDEF leaves it unlisted (piece 5).
- **Shared** (`tests/shaper_comparison.h`): `shaped` and `differenceFromHarfBuzz`, the first glyph that differs, offsets compared or not.

## Marks' tests (`tests/mark_zeroing_test.cpp`)

A hand-built font of A, B, U+0301 and U+034F (CGJ), each case checked against HarfBuzz: a mark by General_Category zeroed and moved back without GPOS, kept in place beside GPOS; GDEF's classes over the character's; the `kern` table kerning across a mark, and a mark starting a pair; CGJ never a mark, seen through a GPOS lookup ignoring marks; marks kept beside a `kern` state machine (a do-nothing format 1 subtable HarfBuzz accepts); offsets kept beside a cross-stream subtable, where HarfBuzz places no mark by its fallback.

## The tests' oracle (`tests/harfbuzz_shaper.h`)

HarfBuzz 15.2.0, built from its one-file source as the library `harfbuzz` that only `tests` links (`build.md`, `third_party/`); the engine never includes it.

- **`lookupsWithHarfBuzz(fontBytes, faceIndex, table, features, language)`:** the GSUB or GPOS lookups HarfBuzz's shape plan holds for a left-to-right Latin run (`hb_ot_shape_plan_collect_lookups`), sorted; `latinSubstitutions` is `kerningOnly` with piece 3's substitutions back on and the automatic fractions off.
- **`shapeWithHarfBuzz(fontBytes, faceIndex, text, features)`:** a UTF-16 run shaped as left-to-right Latin in English, set rather than guessed so HarfBuzz picks the script `Kerning::read` picks. Each `HarfBuzzGlyph` holds the glyph, its cluster (the UTF-16 index it came from) and its advance and offsets in font units: a new HarfBuzz font's scale is its units per em.
- **`kerningOnly`, the default features:** every feature HarfBuzz's default shaper turns on for horizontal text, turned off but `kern`, as `hb-shape --features` writes them. Each later piece of shaping turns its features back on. Normalization has no feature to turn off, so tests keep to text those leave alone.
- **Its own tests** (`tests/harfbuzz_shaper_test.cpp`): Ahem's advances, clusters counting a pair of surrogates as two, DejaVu Sans' A and V kerned as our `Kerning` kerns them, and `fi` kept as two glyphs by `kerningOnly` but joined by HarfBuzz's defaults.
