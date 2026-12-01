# Paint

Covers: `src/paint/`

What a laid-out page paints, as plain commands, and drawing them into pixels on the CPU. Layer 7, above `layout/`. The research and the plan are `docs/research/FIRST_LAYOUT.md` (Painting, and what Ocelot takes).

## The display list (`paint/display_list.h`)

- **`DisplayList`:** the canvas colour under everything, then `GlyphRun` commands in paint order, and every run's glyphs in one buffer of their own (`layout::PlacedGlyph`), as Ladybird's.
- **`GlyphRun`:** its left and baseline in page coordinates (`LayoutUnit`), its face by glyph cache id (`layout::FontCache::faceWithId` finds it), pixel size, colour, its first glyph and count in the buffer, and its ink rows (`inkTop` to before `inkBottom`): the face's `head` box scaled about the snapped baseline, widened by the glyphs' furthest offsets, a row more each side. A font whose box lies only misdraws its own text on a partial repaint. Values only, no pointers, so a list can cross to another process as a message (rule 9).
- **Recorded once in page coordinates,** so a scroll never records again. Fill rects join the runs in one list when something has a background; before the CSS parser nothing does.
- **`recordDisplayList(viewport, scheme)`:** CSS 2.1 Appendix E's order for normal flow without positioning: block backgrounds (none yet), then text runs in tree order, each fragment's place added to its parent's. The canvas is `Canvas` in the page's used scheme (`css::defaultColorScheme`, light, unless given). A run whose text has no face is left out. Recursive, a level a fragment, as layout. Then indexed. Cost: O(fragments + glyphs) and a sort of runs by top, which tree order mostly already is; 36 B a run and 12 B a glyph.
- **Finding runs** (`glyphRunsCrossing(list, top, bottom)`): `runsByTop` holds the runs sorted by `inkTop` (stable, so ties keep paint order), `tallestRun` the most rows one covers; two binary searches take the runs starting from `tallestRun` above the band to its bottom, those ending past its top kept, returned in paint order. O(log runs + found), the list sorted by top edge of the plan; an R-tree when positioning arrives. `indexGlyphRuns` builds the index.

## Raster (`paint/raster.h`)

`rasterize(list, origin, damage, buffer, drawing)` paints the damaged rect anew, nothing outside it changed: cleared to the canvas, then the runs crossing its rows drawn in paint order through `text::drawGlyph`, clipped to the rect. `origin` is the page point at the buffer's top-left (scrolling's, later). The window's page paints through it (`app::PageView`, `window.md`). A glyph sits at its run's left plus its x less the origin, rounded to a quarter pixel across (the glyph cache's phase), and at its run's baseline snapped by `LayoutUnit::round` (as Blink snaps paint offsets) plus its rounded y, less the origin. `GlyphDrawing` holds the font cache that turns ids into faces, the glyph cache and the gamma. A run whose face is gone draws nothing; rows past the int range are skipped. Cost: the rect's pixels and the runs crossing its rows, not the page's length.

## Tests

`paint_tests.exe` (`tests/display_list_test.cpp`): pages laid out in Ahem (`tests/laid_out_page.h`) with every place worked out by hand: the canvas in each scheme, runs on the page across nested blocks, each run's face, size and colour, the glyph buffer; fragments made by hand for a colour no page can set yet, a run with no face and glyph offsets widening the ink rows; the runs crossing bands of rows found in paint order. `tests/raster_test.cpp`, pixels in Ahem worked out by hand: text on the canvas, only the damage changed, a repainted rect equal to the whole painted (clipped, not mixed twice), each crossing run drawn, the origin, a glyph's offset, a missing face.
