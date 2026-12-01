# Paint

Covers: `src/paint/`

What a laid-out page paints, as plain commands, and later drawing them. Layer 7, above `layout/`. The research and the plan are `docs/research/FIRST_LAYOUT.md` (Painting, and what Ocelot takes).

## The display list (`paint/display_list.h`)

- **`DisplayList`:** the canvas colour under everything, then `GlyphRun` commands in paint order, and every run's glyphs in one buffer of their own (`layout::PlacedGlyph`), as Ladybird's.
- **`GlyphRun`:** its left and baseline in page coordinates (`LayoutUnit`), its face by glyph cache id (`layout::FontCache::faceWithId` finds it), pixel size, colour, and its first glyph and count in the buffer. Values only, no pointers, so a list can cross to another process as a message (rule 9).
- **Recorded once in page coordinates,** so a scroll never records again. Fill rects join the runs in one list when something has a background; before the CSS parser nothing does.
- **`recordDisplayList(viewport)`:** CSS 2.1 Appendix E's order for normal flow without positioning: block backgrounds (none yet), then text runs in tree order, each fragment's place added to its parent's. The canvas is `Canvas` in the page's scheme (`css::pageColorScheme`, light). A run whose text has no face is left out. Recursive, a level a fragment, as layout. Cost: O(fragments + glyphs), 28 B a run and 12 B a glyph.

## Tests

`paint_tests.exe` (`tests/display_list_test.cpp`): pages laid out in Ahem (`tests/laid_out_page.h`) with every place worked out by hand: the canvas, runs on the page across nested blocks, each run's face, size and colour, the glyph buffer; and fragments made by hand for a colour no page can set yet and a run with no face.
