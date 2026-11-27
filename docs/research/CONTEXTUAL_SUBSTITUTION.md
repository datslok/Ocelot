# Contextual substitution: GSUB lookup types 5 and 6

What OpenType's contextual and chained contextual substitutions hold, how HarfBuzz runs them, what the fonts on this Windows 11 machine ask, and the options for Ocelot. Latin shaping piece 4; split from `SHAPING.md`, which covers the rest of shaping. Read on Nov 27, 2026. Marked **[inf]**: a reading of the cited source, not something it states.

## The spec (OpenType 1.9.1)

The six formats live in the common tables ([chapter2](https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2), `#seqctxt1` to `#seqctxt3`, `#chseqctxt1` to `#chseqctxt3`); [GSUB](https://learn.microsoft.com/en-us/typography/opentype/spec/gsub) types 5 and 6 use them.

- **Format 1, glyphs:** a Coverage of first glyphs, a rule set each, each rule the input's other glyphs (and in the chained form backtrack and lookahead glyphs) and its records. **Format 2, classes:** a Coverage, then rule sets by the first glyph's class in a ClassDef (chained: three ClassDefs, backtrack, input, lookahead). **Format 3, coverages:** one rule, a Coverage for each position.
- **Matching first:** "An input sequence pattern is matched against the current glyph sequence before any substitution actions are performed." The first rule that matches wins [inf: as in ligature sets].
- **Records in their order:** "these are processed in the specified order", and "each substitution action on the glyph sequence applies to the results from the preceding sequence lookup records"; a record's sequenceIndex counts positions in the sequence "as modified by the actions of preceding" records (four glyphs whose middle two ligate leave "three glyphs in the sequence context, not four"). Records need not be in position order.
- **Lookup flags:** they "affect pattern matching for other glyphs in the input sequence but not the current glyph", and in the chained form backtrack and lookahead too; a nested lookup runs under its own flag, not the outer one's.
- **Backtrack** is "specified in reverse logical order" (nearest glyph first); lookahead in logical order. Substitutions only touch the input; backtrack and lookahead matching "is not restricted to the glyph sequence to which the associated feature was applied". After a match the pass moves past the input, not the lookahead.
- No limit on nesting or length is stated.

## How HarfBuzz 15.2.0 runs them

Read in `hb-ot-layout-gsubgpos.hh`, `hb-ot-layout.cc`, `hb-ot-layout-gsub-table.hh`, `hb-buffer.cc`, `hb-limits.hh`.

- **The buffer is an input and an output:** a pass reads `info` from `idx` and writes `out_info`, as ours reads `glyphs` and writes `written`. **Backtrack matches the output** (`match_backtrack` walks `out_info` back), so it sees what this same pass already wrote; **input and lookahead match the input** (`match_input`, `match_lookahead`).
- **Two skipping rules** (`matcher_t::init`): input matching skips by the flag and default-ignorables, ZWNJ blocking, ZWJ skipped (`auto_zwj`); backtrack and lookahead (`context_match`) also skip both ZWNJ and ZWJ and ignore feature masks.
- **Input match** is the ligature one (`match_input`): positions noted in `match_positions`, the rule refused when components belong to different parts of an earlier ligature. A rule longer than `HB_MAX_CONTEXT_LENGTH` (64) never applies.
- **Order of matching** (`chain_context_apply_lookup`): input, then lookahead from the input's end, then backtrack; any miss and the next rule is tried.
- **Applying records** (`apply_lookup`): for each record in order, `buffer->move_to` its match position, which moves glyphs from input to output or, rewinding, back again; the nested lookup is applied there once (`recurse`); after it the pass moves to the input's end. A record past the input is skipped.
- **Length changes:** when a nested lookup changes the glyph count by n, HarfBuzz assumes n glyphs were added right after the current position or n positions after it removed, shifts the later match positions, and never moves the end before the current position. Its own comment calls the shrinking case wrong in two ways (a multiple substitution to nothing deletes the current glyph; a nested flag can make the removed glyphs others; [discussion 3538](https://github.com/harfbuzz/harfbuzz/discussions/3538)). Tests against HarfBuzz need its rule, not a better one.
- **A nested lookup** (`SubstLookup::dispatch_recurse_func`) runs under its own flag and mark filtering set, the outer ones put back after, at the position without checking its flag there, as the spec says of the current glyph; a lookup of one subtable skips its digest too. Any type nests, contextual ones included, through extensions.
- **Limits:** nesting 64 deep (`HB_MAX_NESTING_LEVEL`); `max_ops`, a work budget of 65536 a glyph, at least 524288 (`HB_BUFFER_MAX_OPS_FACTOR`, `_MIN`), charged for each nested lookup, each glyph `move_to` moves, each skipped record, each pass (length / 16) and long skips (1 in 32). Out of budget the buffer is marked failed and shaping stops. Without it a font nesting a lookup into itself 64 deep with several records a level costs exponential time.
- **Speed:** each subtable's digest from its first Coverage; format 2 keeps each glyph's class in the buffer's spare `syllable` byte for the pass (`context_cache_func`); rule sets of more than 4 rules match their first two glyphs before calling the matcher (`RuleSet::apply` fast path, as `LigatureSet`'s).
- **Not for Latin:** reverse chaining (type 8, backward pass); per-syllable matching and masks (Indic, Arabic).

## HarfBuzz's work budget, charge by charge (for piece 4d3)

Read in HarfBuzz 15.2.0's `hb-buffer.cc`, `hb-buffer.hh`, `hb-ot-layout.cc`, `hb-ot-layout-gsubgpos.hh`, `hb-limits.hh`. One operation stands for roughly 100 ns of shaping (HarfBuzz's comment on `charge_skipped`). A charge subtracts, then fails the buffer (`successful` false) when the budget is below 0, so a budget of exactly 0 still succeeds.

- **Size** (`hb_buffer_t::enter`, at the start of shaping): the run's length times 65536 (`HB_BUFFER_MAX_OPS_FACTOR`), clamped to at least 524288 (`_MIN`) and at most 0x3FFFFFFF (`_DEFAULT`). GSUB and GPOS share it.
- **Each pass** (`apply_string`): the buffer's length / 16, before the pass, even at no glyph applied. A lookup the digest rules out (`may_intersect` in `hb_ot_map_t::apply`) runs no pass and is not charged.
- **Each nested lookup** (`recurse`): 1, after the nesting check.
- **Each record skipped** in `apply_lookup` (past the input, or at a position earlier records deleted): 1. The records loop runs while `successful`; after moving to a record's glyph, a budget at 0 or less ends the records without failing (`max_ops <= 0`), then the final `move_to` the end.
- **Moving the buffer** (`move_to`): 1 a glyph moved, forward or back; does nothing once failed. Rewinding past what was read first shifts the input forward (`shift_forward`), charged the glyphs from the position to the input's end. Each charge comes before its copy, so a failed move leaves the buffer as it was.
- **Cluster merges:** `merge_clusters` and `merge_out_clusters` charge the ranges they extend into; `delete_glyph` merging backward charges the glyphs it renumbers. All do nothing once failed.
- **Skipping while matching** (`skipping_iterator_t::next`, `prev`, `charge_skipped`): a run of skipped glyphs, its length / 32, so short runs are free.
- **Ligatures:** the walk back over an earlier ligature's glyphs in `match_input` (`out_len - j`), as each match attempt repeats it; renumbering the marks after a new ligature in `ligate_input` (`i - idx`), since ligatures over the same marks would be quadratic.
- **Not in Ocelot's work:** break flags (`_infos_set_glyph_flags`), masks over ranges (`set_masks`, for features given a range), `charge_ops` (the would-apply context's, not shaping's). Normalization's `merge_out_clusters` waits for composing marks (`latin-shaping-2`).
- **Out of budget:** `apply_forward` stops, `sync` throws the pass's output away, and no later lookup runs; nothing is positioned.

## What Windows' fonts ask (measured, 166 faces, fontTools)

Features `rvrn`, `ltra`, `ltrm`, `ccmp`, `locl`, `rlig`, `liga`, `clig`, `calt`, `rclt` of `latn`'s default language system, else `DFLT`'s; nested lookups followed.

- **81 faces have contextual lookups,** Segoe UI, Arial, Times New Roman, Tahoma, Calibri, Cambria, Consolas, Candara, Constantia, Corbel and Sitka among them. Planned ones by feature: `ccmp` 142, `calt` 110, `rclt` 81, `clig` 10, `liga` 5.
- **Subtables by format:** chained 3 (coverages) 1179, chained 2 (classes) 346, chained 1 (glyphs) 5; context 3 17, context 1 13, context 2 4.
- **Rules:** backtrack up to 2, input up to 5, lookahead up to 6, 3 records at most a rule; most (31047) are one input glyph and one lookahead glyph. Rule sets hold at most 4 rules, so HarfBuzz's fast path (over 4) never runs on these fonts. No record past the input, none out of position order.
- **Nested lookups:** single 31768, multiple 230, ligature 24, alternate 1, context 12, chained context 341; 32376 of them are lookups no planned feature lists, so every lookup a record names must be read. 353 contextual lookups sit one level down, none deeper. 280 nested lookups have another flag than the lookup naming them.

## Options for Ocelot

- **A. HarfBuzz's buffer:** one `GlyphBuffer` of input, output, position and `moveTo` (rewinding included); the single, multiple and ligature passes moved onto it unchanged in result, then contextual lookups apply nested ones at a position as HarfBuzz does. The same results by construction, the nested ligatures and contexts that reach past the match included. Cost: rewriting piece 3's two passes (their tests must stay as they are).
- **B. A window:** keep today's passes; for a match, copy its input into a small vector, apply the records there, write it out. Less to change, but a nested lookup could not see the backtrack or glyphs past the match, so a nested ligature or context there would differ from HarfBuzz and the spec [inf: the spec ties matching to the whole sequence].
- **A work budget as HarfBuzz's** in either: the fonts are trusted system fonts now, web fonts come in phase 3, and a font nesting a lookup into itself would otherwise hang the engine (rule 9).
- **Cost** [inf]: grows with the glyphs a lookup's digest lets through, times the rules tried there; a rewind moves at most the match's glyphs (64). RAM: views of the font's bytes, a digest of 24 bytes a subtable and 48 a lookup, every lookup the records name read once a font (a few hundred in Segoe UI [inf]); nothing idle or in the background.
