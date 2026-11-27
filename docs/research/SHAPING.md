# Latin shaping

What a shaper must do for Latin text in shipped engines and in CSS, what the fonts on this Windows 11 machine ask of one, how browsers cache shaped text, and the options for Ocelot. Kerning's tables: `KERNING.md`. Read on Nov 26, 2026 (HarfBuzz `main`, Chromium `main`, gecko-dev `master`, WebKit `main`, Ladybird `master`, csswg-drafts). Marked **[inf]**: a reading of the cited source, not something it states.

## What CSS requires

- **Always on** ([CSS Fonts 4, default features](https://drafts.csswg.org/css-fonts-4/#default-features)): "Required ligatures, common ligatures and contextual forms must be enabled by default (OpenType features: rlig, liga, clig, calt), along with localized forms (locl), and features required for proper display of composed characters and marks (ccmp, mark, mkmk). These features must always be enabled, even when the value of the font-variant and font-feature-settings properties is normal."
- **Kerning:** `font-kerning` starts as `auto`, "at the discretion of the user agent"; Blink adds nothing for `auto`, as "kern/vkrn are enabled by default in HarfBuzz" ([font_features.cc](https://github.com/chromium/chromium/blob/main/third_party/blink/renderer/platform/fonts/shaping/font_features.cc)).
- **Letter spacing turns optional ligatures off** ([CSS Fonts 4 precedence, step 11](https://drafts.csswg.org/css-fonts-4/#feature-variation-precedence); [CSS Text 3](https://drafts.csswg.org/css-text-3/#letter-spacing-property)): "user agents should not apply optional ligatures", with `font-feature-settings` winning. Blink turns off `liga`, `clig`, `calt`; Gecko `liga`, `clig`, `dlig`, `hlig` ([gfxFont.cpp](https://github.com/mozilla/gecko-dev/blob/master/gfx/thebes/gfxFont.cpp)); Ladybird as Gecko, keeping `rlig` ([TextLayout.cpp](https://github.com/LadybirdBrowser/ladybird/blob/master/Libraries/LibGfx/TextLayout.cpp)).

## HarfBuzz's default shaper, which Latin uses

- **Features** ([hb-ot-shape.cc](https://github.com/harfbuzz/harfbuzz/blob/main/src/hb-ot-shape.cc)): `common_features` abvm, blwm, ccmp, locl, mark, mkmk, rlig; `horizontal_features` calt, clig, curs, dist, kern, liga, rclt; before them `rvrn` and a stage break, `ltra`/`ltrm` for left to right, `frac`/`numr`/`dnom` added off. A feature only picks lookups: within a stage they run in the font's lookup order [inf: hb-ot-map.cc not read].
- **The shaper itself** ([hb-ot-shaper-default.cc](https://github.com/harfbuzz/harfbuzz/blob/main/src/hb-ot-shaper-default.cc)): no hooks; normalization "composed diacritics"; marks zeroed by GDEF after GPOS; fallback positioning on.
- **The pipeline:** Unicode properties and clusters; normalize; map to glyphs; glyph classes (GDEF, or made up); GSUB; advances from `hmtx`; GPOS; marks' advances zeroed; fallback mark placement; default-ignorables (ZWJ, ZWNJ) hidden.
- **Normalization** ([hb-ot-shape-normalize.cc](https://github.com/harfbuzz/harfbuzz/blob/main/src/hb-ot-shape-normalize.cc)): "decomposition and recomposition only happens if the font supports the resulting characters"; a one-character cluster the font draws is left alone; marks reordered by combining class (not past 32 marks); a mark composes with the starter before it only when the font has the composed character. So e + U+0301 becomes é only with a glyph for U+00E9.
- **Marks without GPOS** ([hb-ot-shape-fallback.cc](https://github.com/harfbuzz/harfbuzz/blob/main/src/hb-ot-shape-fallback.cc)): placed from glyph boxes with a gap of 1/16 em: above and below marks centred on the base's advance (left, right and double kinds aligned accordingly), above marks set on the base's top, below marks under its bottom, several stacking; no boxes, "zero marks and go home".
- **Glyph classes without GDEF** (`hb_synthesize_glyph_classes`): `klass = (gen_cat != NON_SPACING_MARK || is_default_ignorable) ? BASE_GLYPH : MARK`: only Mn marks, never default-ignorables ("COMBINING GRAPHEME JOINER"); no ligature classes.

- **Spaces a font lacks** (`decompose_current_character` in [hb-ot-shape-normalize.cc](https://github.com/harfbuzz/harfbuzz/blob/main/src/hb-ot-shape-normalize.cc), `_hb_ot_shape_fallback_spaces` in hb-ot-shape-fallback.cc, `space_fallback_type` in [hb-unicode.hh](https://github.com/harfbuzz/harfbuzz/blob/main/src/hb-unicode.hh), read in 15.2.0): a Zs character the font lacks, after its canonical decomposition (U+2000, U+2001 to U+2002, U+2003), becomes the font's U+0020 glyph, sized before GPOS: em, 1/2, 1/3, 1/4, 1/5 (thin), 1/6, 1/16 (hair) em rounded, 4/18 em truncated (U+205F), the first digit 0 to 9's advance (figure), "."'s else ","'s (punctuation), half the space's (narrow no-break). No U+0020 glyph: `.notdef`. U+2011 a font lacks becomes U+2010's glyph.
- **Default-ignorables** (`hb_ot_hide_default_ignorables`, `hb_ot_zero_width_default_ignorables` in hb-ot-shape.cc): Unicode's Default_Ignorable_Code_Point but U+115F, U+1160, U+3164, U+FFA0 (Hangul fillers, "the way Uniscribe has implemented them is with regular spacing glyphs") and U+1BCA0..1BCA3 ([issue 503](https://github.com/harfbuzz/harfbuzz/issues/503)). Zero advance and x offset after GPOS, then shown as the U+0020 glyph, removed when there is none. GPOS's matching skips them [inf: `may_skip` in hb-ot-layout-gsubgpos.hh], so "A" U+200B "V" still kerns. Unicode 18's list is the one HarfBuzz's comment quotes from Unicode 14.

- **Grapheme clusters** (`hb_set_unicode_props`, `hb_form_clusters` in hb-ot-shape.cc): a character continues the cluster before when it is a mark (Mn, Mc, Me), ZWJ or an Extended_Pictographic right after one, an emoji modifier (U+1F3FB..1F3FF), a regional indicator after one that starts a cluster, U+FF9E, U+FF9F or a tag (U+E0020..E007F); never ASCII, letters or Zs. Each cluster takes its first character's index (HB_BUFFER_CLUSTER_LEVEL_MONOTONE_GRAPHEMES, the default).
- **Mark widths** (`hb_synthesize_glyph_classes`, `zero_mark_widths_by_gdef`, `hb_ot_shape_plan_t` setup in hb-ot-shape.cc): GDEF's glyph classes when it has a GlyphClassDef, else per character Mn and not default-ignorable as a mark, the rest as bases, which lookup flags then skip by. The default shaper zeroes marks' advances after GPOS (BY_GDEF_LATE), unless the `kern` table has a state-machine subtable; without GPOS each mark's offset first moves back by its advance, so it hangs over the glyph before, and fallback mark positioning follows. Measured here: 148 of 166 faces have glyph classes, 148 have GPOS (16 have neither); only Ebrima's two class an ASCII character (U+0060) as a mark.

## What Windows' fonts ask (measured)

All 166 faces in `C:\Windows\Fonts` and the user's fonts, read with fontTools; features of `latn`'s default language system, else `DFLT`'s, as HarfBuzz picks.

| Feature | Faces | Lookups by GSUB type |
|---|---|---|
| `kern` | 97 | (GPOS, built) |
| `ccmp` | 88 | 2 multiple 12, 4 ligature 128, 5 context 6, 6 chained context 137 |
| `mark`, `mkmk` | 69, 49 | (GPOS mark attachment) |
| `liga` | 47 | 4 ligature 49, 6 chained context 5 |
| `calt` | 33 | 1 single 10, 6 chained context 110 |
| `rlig`, `clig`, `locl`, `rclt` | 4, 2, 2, 3 | ligature, chained context, single |

- **Ligatures from plain letters** (`liga`, `clig`, `rlig`): fi and fl in 42 faces, ff, ffi, ffl in 41, fj and others in 27, tt in 13; Calibri makes 20 (fb … tti).
- **None in the main UI and web fonts:** Segoe UI, Arial, Times New Roman, Verdana, Georgia, Tahoma and Consolas make no ligature from plain letters; Segoe UI, Arial and Times kern and position marks. Cambria has `liga` but no plain-letter ligature in it [inf: its ligatures are of other glyphs].
- **GDEF in 150 of 166 faces;** GSUB 154, GPOS 148.

## GSUB as HarfBuzz runs it (piece 3)

Read in HarfBuzz 15.2.0's source (`hb-ot-map.cc`, `hb-ot-layout-gsubgpos.hh`, `hb-ot-layout.cc`, `OT/Layout/GSUB/`); Blink, Gecko, Ladybird and Servo shape through HarfBuzz, so this is what they do.

- **Which lookups, in what order** (`hb_ot_map_builder_t::compile`): the language system's features that are on, plus its required feature; GSUB in two stages, `rvrn` alone, then `ltra`, `ltrm`, `ccmp`, `locl`, `rlig`, `liga`, `clig` (and `calt`, `rclt`, piece 4). Within a stage each feature's lookups are joined, sorted by lookup index and run once each, so the font's LookupList order decides, not the features'.
- **The language system:** the script's LangSys for the language tag, else its default. Blink sets the buffer's language from the font's locale, a `font-language-override` first (`GetLanguageFromFontDescription` in harfbuzz_shaper.cc); Gecko the same, else `HB_OT_TAG_DEFAULT_LANGUAGE` [inf: gfxHarfBuzzShaper.cpp read through a summary].
- **A lookup's pass** (`apply_forward`): forward over the run; at each glyph the lookup's flag decides (GDEF classes, as in kerning); the first subtable that applies wins and the pass moves past its output, so a lookup never rereads what it made. A lookup whose coverage cannot meet the run's glyphs is skipped whole by a small digest of glyph ids (`hb_set_digest_t`).
- **Single** (type 1, formats 1 and 2): the glyph replaced in place. **Multiple** (type 2): one glyph becomes its sequence, each output keeping the input's cluster and a component number; a sequence of one replaces in place; an empty one deletes the glyph, which "Spec disallows ... but Uniscribe allows" (`delete_glyph` merges a lone cluster into a neighbour's).
- **Ligature** (type 4): the glyph's LigatureSet tried in order, the first match wins. The components after the first are matched skipping what the flag skips and default-ignorables, but ZWNJ, CGJ, Mongolian free variation selectors and tags block (`may_skip`: "COMBINING GRAPHEME JOINER should not be skipped during GSUB either"); ZWJ is skipped for every feature here (`auto_zwj`). The ligature takes the first component's place, glyphs skipped between components stay right after it, and clusters merge over the whole span (`ligate_input`).
- **Ligature ids** (`match_input`, `ligate_input`): a ligature gets an id and its component count; each mark skipped inside it gets the id and the component it follows. Components may not come from different parts of an earlier ligature. GPOS mark-to-ligature reads them (mark attachment, `latin-shaping-2`).
- **Classes after a substitution** (`_set_glyph_class`): with GDEF's classes, the new glyph's GDEF class. Without, a ligature of a base is classed a ligature, a base and marks stay a base, marks alone stay marks; a multiple substitution of a ligature makes base glyphs; else the class is kept.
- **Advances come after GSUB** (`hb_ot_position_default`), so a new glyph's hmtx advance counts; fallback spaces are sized there too.

### HarfBuzz's digest (`hb-set-digest.hh`, read for 3e3b)

- **What it is:** three 64-bit masks. A glyph id sets, in each, the bit its id shifted right by 4, 0 and 6 picks from its low 6 bits; it may be in the set when all three bits are set. False yes, never false no. A range sets every bit between its ends, a mask going full when the range spans 64 or more steps of that shift. The shifts: "No science in these. Intuition and testing only."
- **Built once a face** (`hb_ot_layout_lookup_accelerator_t::create`): each subtable's digest from its Coverage (`collect_coverage`); a lookup's is its subtables' joined. A ligature lookup also gets `digest_second`, the second component of every ligature, full when a ligature has one component.
- **Three checks** (`hb_ot_map_t::apply`, `apply_forward`, `hb_applicable_t::apply`): a lookup whose digest, or second digest, shares no bit with the run's is skipped whole; a glyph the lookup's digest rejects is stepped past; a subtable whose digest rejects the glyph is not searched.
- **The run's digest:** built from the run's glyphs before GSUB; each glyph a substitution writes is added (`_set_glyph_class`), none taken out, so it only grows into extra yeses.
- **Cost:** 24 bytes a subtable, 48 a lookup; a few shifts and ANDs a glyph and lookup where a Coverage search was.

### What Windows' fonts ask of piece 3 (measured, 166 faces, fontTools)

Features `rvrn`, `ltra`, `ltrm`, `ccmp`, `locl`, `rlig`, `liga`, `clig` of `latn`'s default language system, else `DFLT`'s or `dflt`'s.

- **Lookup types** (extensions resolved, counted per face): single 3, multiple 12, ligature 179, context 6, chained context 151; no alternate (3) or reverse chaining (8). 20 faces use only types 1, 2, 4; 78 also have contextual lookups (piece 4, [CONTEXTUAL_SUBSTITUTION.md](CONTEXTUAL_SUBSTITUTION.md)); 34 have none of these features, 12 no GSUB, 18 no `latn`/`DFLT`, 4 no default language system.
- **Per face:** at most 11 lookups, median 2. Ligatures of up to 6 components. No empty multiple sequence, no required feature.
- **Lookup flags:** 0 in 274, mark attachment classes (256, 512, 768) in 58, mark filtering sets (16) in 18, IgnoreMarks in 1: every kind kerning already skips by.
- **Language systems under `latn`:** ROM 67, TRK 59, LTH 27, IPPH 16, MOL, AZE, CRT 2 each, ENG and five more 1; HarfBuzz's English ("ENG") is in one face, its lookups the default's. So `locl` matters only for those languages.
- **FeatureVariations** (the `rvrn` route): Bahnschrift alone, 2 records.

## Caching shaped text

| Engine | What is kept | Limits | Source |
|---|---|---|---|
| Firefox | Each font's shaped words (`gfxShapedWord`), keyed by text, flags, script, language, scale | Words up to 32 characters, 10000 entries, all flushed when over; entries aged by a 60 s timer, gone after about 3 minutes unused [inf] | [gfxFont.h](https://github.com/mozilla/gecko-dev/blob/master/gfx/thebes/gfxFont.h), [StaticPrefList.yaml](https://github.com/mozilla/gecko-dev/blob/master/modules/libpref/init/StaticPrefList.yaml) |
| Blink | Whole inline paragraphs shaped at once, unchanged items reused; a line's edges reshaped unless the break is safe to break (HarfBuzz's flag) | `NGShapeCache`: short whole text nodes (30 characters, 2048 entries, never evicted, cleared under memory pressure) | [shaping_line_breaker.h](https://github.com/chromium/chromium/blob/main/third_party/blink/renderer/platform/fonts/shaping/shaping_line_breaker.h), [ng_shape_cache.h](https://github.com/chromium/chromium/blob/main/third_party/blink/renderer/platform/fonts/shaping/ng_shape_cache.h) |
| WebKit | Widths of short texts (`TextMeasurementCache`) | 64 characters, 20 MiB, cleared when full; "a cache hit pays for about 3 cache misses" | [TextMeasurementCache.h](https://github.com/WebKit/WebKit/blob/main/Source/WebCore/platform/graphics/TextMeasurementCache.h) |
| Ladybird | Shaped texts per font | 16384 a font, 64 fonts, 4 MiB a thread | [text_layout.rs](https://github.com/LadybirdBrowser/ladybird/blob/master/Libraries/LibGfx/Rust/src/text_layout.rs) |

- **Firefox splits words at spaces** (and no-break spaces), shapes the space alone, and skips the cache for a font whose GSUB or non-kern GPOS involves the space glyph; kerning against a space is dropped unless asked for.
- **Hit rates** ([bug 846215](https://bugzilla.mozilla.org/show_bug.cgi?id=846215), 2013): pages 25.5 to 75.2%, the browser's own UI 78.6 to 90.7%.
- **Costs measured by others:** in Blink kerning was "half of the shaping time" with Roboto, the OpenType path "about 10x" off a bare fast path ([2015](https://chromium.googlesource.com/experimental/website/+/15147f1fa514493d565ecbc160e339218fe5b95e/site/teams/layout-team/eliminating-simple-text.md)); no microseconds a word or glyph published for HarfBuzz.

## Splitting text into runs

- **Blink** (`RunSegmenter`): script, orientation, emoji and small caps together; font fallback inside shaping ([run_segmenter.h](https://github.com/chromium/chromium/blob/main/third_party/blink/renderer/platform/fonts/shaping/run_segmenter.h)). **Firefox** (`gfxFontGroup::InitTextRun`): by script first, then by font ([gfxTextRun.cpp](https://github.com/mozilla/gecko-dev/blob/master/gfx/thebes/gfxTextRun.cpp)).
- **For Latin in one font** [inf]: one left-to-right run per font and style, spaces, digits and punctuation inside it; characters the font lacks show `.notdef` until font fallback.

## Options for Ocelot

- **How much of GSUB and GPOS:** kerning alone keeps Segoe UI, Arial and Times right, but CSS asks for `liga`, `calt`, `ccmp`, `mark` and `mkmk`, and 42 faces here make fi and fl. Single, multiple and ligature substitutions (types 1, 2, 4) are small; chained context (type 6) carries `calt` and most of `ccmp`; mark attachment is GPOS types 4 to 6. HarfBuzz arrives for complex scripts (phase 11), and would cover all of it.
- **Caching:** Firefox's per-word cache grows with distinct words and is simple; Blink's whole-paragraph shaping needs safe-to-break flags to reshape line edges.

## What Ocelot takes (the user's picks)

- **Every feature CSS requires,** in pieces each standing alone: a run with kerning, glyph classes without GDEF, GSUB types 1, 2, 4, then 5 and 6, GPOS mark attachment with HarfBuzz's fallback and composition.
- **Our own shaper in the engine,** kept over moving HarfBuzz in (HarfBuzz 1.5 to 3 times faster, `latin-shaping-2` already done there); asked again before `latin-shaping-2`, where HarfBuzz would save the most work.
- **HarfBuzz as the tests' oracle,** beside hand-built fonts for edge cases; never in the engine. Its 15.2.0 release fetched by SHA-256 (GitHub's for the asset) and its one-file source `src/harfbuzz.cc` built as a library only the tests link: 23 s at `-O0`, no configuration needed. Not `uharfbuzz` as first planned: PyPI's Windows wheels load only in python.org's Python, not MSYS2's (`mingw_x86_64_ucrt_gnu`), and MSYS2's own package is not pinned.
- **Firefox's word cache:** words up to 32 characters per font, its budget in the settings.
