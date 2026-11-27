# Build log: phase 1, part 2

## Phase 1: Text (continued)

### `latin-shaping` (continued)

- Substeps 3e1 and 3e2: `benchmarks/shaping_benchmark` (`ninja bench-shaping`), the user's picks: ours against HarfBuzz's (2 x or more asks for a fix), the copy of an unchanged pass left until the numbers point at it. The digest was the plan, but the first run showed ours 5 to 10 x HarfBuzz's even kerning alone (Georgia, no GSUB lookups: 64 ns a character against 11), so the user's pick (a): each stage timed alone, which add up to the whole (Calibri 322 against 331). cmap 22 to 31 ns a character, GDEF classes 35 to 43, kerning 20 to 120, substitution 13 to 40 a lookup; HarfBuzz caches cmap (256 entries, 1 KB), advances, and the hottest subtable of each lookup, and reads its tables unchecked once sanitized. Suspected first: `base::ByteView`'s reads are out of line in `byte_view.cpp`, a call a read. 3e re-split: 3e3 the fixes, one at a time, each measured.
