# Contextual substitution

Covers: `src/text/context_subtable`, `src/text/context_match`, `tests/context_builder`, `tests/context_subtable_test.cpp`, `tests/context_match_test.cpp`, `tests/nested_lookup_test.cpp`

GSUB's contextual (type 5) and chained contextual (type 6) substitutions as HarfBuzz 15.2.0 runs them, inside substitution's passes (`substitution.md`, which reads the lookups their records name). Sources: `docs/research/CONTEXTUAL_SUBSTITUTION.md`.

## Subtables and matching (`text/context_subtable.h`, `text/context_match.h`)

Read and matched for piece 4; applying them comes with 4d (`docs/research/CONTEXTUAL_SUBSTITUTION.md`).

- **One reader for six formats** (`ContextSubtable::read(subtable, chained)`): types 5 and 6, formats 1 (glyphs), 2 (classes) and 3 (a Coverage a position); a context rule is a chained one with no backtrack or lookahead, as in HarfBuzz. A rule (`ContextRule`) is three `RuleSequence`s, backtrack nearest glyph first as stored, the input past its first glyph, lookahead, and its records in order; each position answers `matches(index, glyph)` by glyph id, by class in its own ClassDef (a context subtable's one serves all three), or by Coverage.
- **Checked whole when read:** every rule set and rule inside the table (each counted array by `ArrayCursor`), every Coverage and ClassDef read; format 1's set count must be its Coverage's, format 2's sets are by class, any number, a class past them having none. A null rule set holds no rules, as the spec allows (DejaVu Sans' class 0 sets are null); a null rule, Coverage or ClassDef, which the spec gives no null, is refused; an input of no glyphs is refused in every format (HarfBuzz refuses it in format 3, reads it as one glyph in 1 and 2). None of these occurs in the 10368 contextual subtables of Windows 11's fonts.
- **Records are kept as they are:** one past the input, or naming a lookup past the list, does nothing when applied, as in HarfBuzz; its rule still matches, so still wins. `appendLookupIndices` lists every record's lookup, so substitution can read the lookups rules name (4b2).
- **Picking the rules** (`rulesFor(glyph)`): nothing for a glyph the subtable does not cover (its digest asked first); format 1's set by Coverage index, format 2's by the glyph's input class, format 3's one rule.
- **Matching a rule** (`matchContext`, `text/context_match.h`, HarfBuzz's `chain_context_apply_lookup`): at a glyph the pass found its flag does not skip, the lookup's subtables in order, each covering it trying its rules in order; the first rule whose input, then lookahead, then backtrack match wins, even one whose records do nothing. The input is matched as a ligature's components (`matchInput`); the lookahead from after its last glyph through the input; the backtrack back through what the pass has written, so it sees what this pass already made behind. Backtrack and lookahead pass over ZWNJ too (`Matching::Context`). The result is the rule, its input's positions and the place after its last glyph, for 4d to apply; the buffer is left as it is.
- **Cost:** a view, a Coverage, three ClassDefs and a digest a subtable (format 3 a Coverage a position), read once a font; rules are read from the font's bytes when asked for, never copied.

## Subtables' tests (`tests/context_subtable_test.cpp`)

Subtables written byte by byte (`tests/context_builder.h`), read without a font: each of the six formats' rules, sequences and records; format 2's set by input class, each sequence by its own ClassDef, class 0 the unlisted glyphs, a class past the sets none; format 3's first input Coverage starting the match; records past the input or the lookup list kept; every record's lookup appended, set by set; a position past a sequence throwing. Refused: an unknown format, a cut header, format 1's set count off its Coverage, a null rule, an input of none (formats 1 and 3, chained and not), a null or broken ClassDef, a null Coverage; every cut of four subtables. DejaVu Sans' 13 subtables (all chained format 2) against fontTools (`tools/dump_font.py`'s `gsub-context` lines): each covered glyph's rules, every position against every glyph, and the records.

## Matching contexts' tests (`tests/context_match_test.cpp`)

Hand-built lookups (`test::lookupOf`) matched on buffers set by hand: backtrack, input and lookahead all needed, the input cut short or the glyphs ended failing; the backtrack nearest first and read from the output, so a glyph written in another's place is what it sees; the lookahead in logical order; the first matching rule of a set and the first matching subtable winning, past ones that fail; a context rule's input alone; format 2 by each sequence's own ClassDef; format 3 by Coverages; marks the flag skips passed over in all three; ZWNJ passed over behind and ahead but blocking the input; an input of 64 matching, of 65 never.

## Nested lookups' tests (`tests/nested_lookup_test.cpp`)

Hand-built fonts whose feature lists only lookup 0 (`featureLookups` in `test::gsubFont`): a lookup named two deep read, one named by none not; a lookup naming itself and a ring of two each read once; records naming a lookup past the list, an alternate one and a broken one leaving them unread, a good one named beside them read though the broken one comes off the work list first; a contextual lookup listing its records' lookups subtable by subtable, its digest its subtables'. Every system face: every contextual subtable of its GSUB reads, and every lookup Latin's substitutions name, to any depth, is read when it can be.
