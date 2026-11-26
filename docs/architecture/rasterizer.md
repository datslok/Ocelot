# Glyph rasterizer

Covers: `src/text/raster_line`, `src/text/flatten`, `src/text/rasterizer`, `src/text/glyph_cache`, `src/text/text_settings`, `tests/exact_coverage`

Glyph outlines to anti-aliased masks: curves to lines, then coverage, then kept in a cache. Reading the outlines: `text.md`. How other engines rasterize, and why this design: `docs/research/RASTERIZER.md`.

## Subpixels (`text/raster_line.h`)

Rasterizing works in integers of 1/256 px (`text::subpixelsPerPixel`), 24.8 fixed point as FreeType's: 256 steps a pixel for 256 levels of coverage, and the same bits on every machine and build, so reference pictures can match exactly. `RasterPoint`, `RasterLine` and `RasterError` live here, shared by both steps.

- **Placing a point:** font units times `pixelsPerUnit × 256` (ppem / unitsPerEm), one multiply in `double` and one rounding (halves away from zero), y turned down; then the glyph's phase `GlyphPlacement::x` added as an integer, so no multiply and add can fuse into another result.
- **Limit:** coordinates within 2^23 subpixels (32768 px) either way (`maxRasterCoordinate`), so every product the flattening forms stays inside 64 bits; past it, or not a number, `RasterError::PointOutOfRange` and no lines.

## Curves to lines (`text/flatten.h`)

`flatten(segments, placement, lines)` turns `appendSegments`' moves, lines, quadratics and closes into `RasterLine`s in subpixels, into a vector the caller keeps (no allocation once grown). Every contour ends where it began: closed by Close, the next MoveTo or the end. Lines of no length are left out.

- **How many lines:** a quadratic's bend `|p0 − 2 p1 + p2|` (the larger of x and y) is four times its farthest distance from its chord, and halving the curve quarters it. It becomes 2^level lines, the least level whose bend / 4^level is at most 1/4 px: FreeType's rule (`gray_render_conic`), except that FreeType floors the bend at each shift, letting a piece bend 3 subpixels more. So each line keeps within 1/16 px of its curve in x and y.
- **Each point from the formula,** `B(t) = p0 + 2t (p1 − p0) + t² (p0 − 2 p1 + p2)` at t = step / 2^level in 64-bit integers, rounded to the nearest subpixel; not by forward differences as FreeType, so no rounding builds up and the last point is the end exactly. At most 10 levels (1024 lines) at the coordinate limit.
- **Cost:** grows with the glyph's segments and how far its curves bend at the size asked; nothing idle.

## Lines to coverage (`text/rasterizer.h`)

`Rasterizer::fill(lines, mask)` gives a `GlyphMask`: one byte a pixel (A8), 0 to 255, over the lines' extent rounded outward to whole pixels, placed by `left` and `top` from the pen. No lines give 0 × 0.

- **Signed areas and a running sum** (font-rs's design, in integers): each edge's piece in a pixel adds there twice the area to its right, `height × (512 − xa − xb)` in subpixels, and the rest of its cover to the next pixel; summing along the row then gives each pixel the winding's area. A full pixel is 131072 (FreeType's cover × 2 × ONE_PIXEL). Edges are split at row and pixel boundaries, each crossing rounded to a subpixel from the edge's own ends, so neighbouring pieces meet and a closed contour's changes along a row add up to zero: nothing leaks rightward.
- **Non-zero rule:** a pixel's coverage is the sum's size, at most a pixel, so either winding fills and an opposite one cuts a hole; to a byte by `(covered × 255 + 65536) / 131072`, so full is 255 exactly (FreeType shifts and clamps 256, showing 99.6% full).
- **Bands of 64 rows:** each band walks every line, keeping the part inside it; text under 64 px tall is one band. Sums in 64 bits, so no count of lines wraps them.
- **Limit:** boxes up to 2048 px a side (`maxMaskSide`), a mask of at most 4 MB; past it `RasterError::GlyphTooLarge` and an empty mask. Larger text will be drawn as outlines clipped to the screen.
- **Cost:** grows with the box and the pixels the edges cross, plus one pass over the lines a band; at most `(width + 2) × 64 × 8` bytes of sums (1 MB at the limit; a 20 px glyph's 20 rows about 3.5 KB), kept between glyphs at the largest size seen. Nothing idle.

## The glyph cache (`text/glyph_cache.h`)

`GlyphCache::mask(key, glyphs, unitsPerEm)` gives a glyph's mask, drawn by `flatten` and `fill` on a miss and kept; as Skia's strike cache, but one level: one hash map over the whole key and a least recently used list, so a lookup costs the same however full it is.

- **The key** (`GlyphKey`): a `FaceId` (a number whoever opens fonts hands out; a path would be a poor name, as one file can be opened twice and web fonts have none), the em's size in 1/64 px (`sizeUnitsPerPixel`, FreeType's 26.6, so keys compare exactly), the glyph, and the phase, 0 to 3 quarter pixels right. Hashed by FNV-1a field by field (`base/hash.h`), never by address (rule 10).
- **The budget:** `text.glyphCacheKilobytes`, 2048 by default (Skia's 2 MiB; `TextSettings` in `text/text_settings.h`), applied by `setBudget`. An entry costs its coverage bytes plus `glyphEntryOverheadBytes` (192: the entry, list and map nodes, a bucket and allocator headers, checked against their sizes when compiled), so the count is the RAM taken. Over it, the least recently used go until a quarter of the budget is free (Skia's "no small purges!").
- **Not kept:** masks past 256 px a side (`maxCachedSide`, Skia's limit) and masks costing more than the budget; they are drawn each miss into the cache's own mask. Glyphs the font or rasterizer refuses are kept empty and counted in `refusals`, so they are not tried again.
- **A mask lives until the cache is next used:** the next call may push it out.
- **Counters** (`GlyphCacheCounters`): hits, misses, evictions, refusals, entries, bytes; for the F4 overlay later.
- **`clear()`** drops every entry and the drawing buffers (up to 1 MB of sums after a big glyph), for a hidden window; nothing calls it until a window draws text.
- **Cost:** a hit is one hash and a list splice; a miss draws the glyph and copies its mask once. RAM at most the budget plus the drawing buffers; nothing idle.

## Tests (`tests/flatten_test.cpp`, `tests/rasterizer_test.cpp`, `tests/glyph_cache_test.cpp`)

- **Flattening:** placing (scale, flip, phase, rounding), closing, the line count at each edge of the rule, points on the curve, every line within the bound on curves of every size and direction (sampled in `double`), the limit and refusals; every DejaVu Sans glyph at 16 and 200 px with every contour closed.
- **Coverage:** exact bytes worked out by hand (fractions of pixels, half a pixel, the box left of and above the pen, holes and both windings, a rectangle over three bands, Ahem's square at a quarter-pixel phase), the limits, hostile lines (2000 random ones, a rectangle 100000 times over).
- **The oracle** (`tests/exact_coverage.h`): each contour clipped against each pixel's square (Sutherland and Hodgman) in `double`, signed areas added, their size; another way to the same meaning, on the very lines `flatten` made. DejaVu Sans' Latin letters and digits at 9 and 16 px in all four phases, some at 33.3 and 100 px, and a slanted edge across bands, each pixel within one level of it (crossings rounded to subpixels move an edge by under 1/256 px).
- **The cache:** a miss then a hit giving the rasterizer's own bytes; size and phase drawn as the key says (10.5 px, half a pixel right); each part of the key its own entry; the least recently used out first, two at once where one would do; the budget never passed over 338 DejaVu glyphs; Ahem's glyph 0 kept at exactly 256 px tall and not at 257; masks past the budget drawn, not kept; refusals kept empty; `clear`, `setBudget`, and a bad phase or em refused. FNV-1a against its authors' test vectors (`tests/hash_test.cpp`).
