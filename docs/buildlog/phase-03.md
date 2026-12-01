# Build log: phase 3

## Phase 3: CSS and the first layout

### `page-on-screen` (Dec 1, 2026)

- Researched in `docs/research/FIRST_LAYOUT.md` by three parallel readers (default sheets and computed style; boxes, blocks and lines; painting, display lists and scrolling): every engine with a cascade parses a default sheet (Blink 91 KB, Ladybird 98 KB), none keeps a tag-to-style table in code; Ladybird's layout and painting have moved to Rust. The user wanted the page on screen early, so phase 3 was reordered: the page styled by the spec's defaults first, the CSS parser and cascade after. The user picked option C, the spec's rules as data matched by tag name, over styles in code (A) or the parser first (B).
- Substep 1: computed style in two shared groups (inherited, box), the §15.3 rules whose selectors are tag names alone in a table of one list a known name, and a resolver whose cache gives siblings of one tag under one parent style one style. Keys are style indices, not addresses (rule 10). `medium` kept as a flag so monospace under a default size takes 13 px, as Chrome and Firefox, while `code` in an `h1` keeps 32 px; `larger` and `smaller` by 1.2, Chrome's 13.33 px for `small`. 21 tests passed on the first build; 14 plants, all caught. Cannot be caught yet: the cascade's order (no tag gets two conflicting default declarations) and bolder below 350 (no default weight is under it).
