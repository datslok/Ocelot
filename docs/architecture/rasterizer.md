# Glyph rasterizer

Covers: `src/text/flatten`

Glyph outlines to anti-aliased masks: curves to lines, then coverage. Reading the outlines: `text.md`. How other engines rasterize, and why this design: `docs/research/RASTERIZER.md`.

## Subpixels

Rasterizing works in integers of 1/256 px (`text::subpixelsPerPixel`), 24.8 fixed point as FreeType's: 256 steps a pixel for 256 levels of coverage, and the same bits on every machine and build, so reference pictures can match exactly.

- **Placing a point:** font units times `pixelsPerUnit × 256` (ppem / unitsPerEm), one multiply in `double` and one rounding (halves away from zero), y turned down; then the glyph's phase `GlyphPlacement::x` added as an integer, so no multiply and add can fuse into another result.
- **Limit:** coordinates within 2^23 subpixels (32768 px) either way (`maxRasterCoordinate`), so every product the flattening forms stays inside 64 bits; past it, or not a number, `RasterError::PointOutOfRange` and no lines.

## Curves to lines (`text/flatten.h`)

`flatten(segments, placement, lines)` turns `appendSegments`' moves, lines, quadratics and closes into `RasterLine`s in subpixels, into a vector the caller keeps (no allocation once grown). Every contour ends where it began: closed by Close, the next MoveTo or the end. Lines of no length are left out.

- **How many lines:** a quadratic's bend `|p0 − 2 p1 + p2|` (the larger of x and y) is four times its farthest distance from its chord, and halving the curve quarters it. It becomes 2^level lines, the least level whose bend / 4^level is at most 1/4 px: FreeType's rule (`gray_render_conic`), except that FreeType floors the bend at each shift, letting a piece bend 3 subpixels more. So each line keeps within 1/16 px of its curve in x and y.
- **Each point from the formula,** `B(t) = p0 + 2t (p1 − p0) + t² (p0 − 2 p1 + p2)` at t = step / 2^level in 64-bit integers, rounded to the nearest subpixel; not by forward differences as FreeType, so no rounding builds up and the last point is the end exactly. At most 10 levels (1024 lines) at the coordinate limit.
- **Cost:** grows with the glyph's segments and how far its curves bend at the size asked; nothing idle.

## Tests (`tests/flatten_test.cpp`)

Placing (scale, flip, phase, rounding), closing, the line count at each edge of the rule, points on the curve, every line within the bound on curves of every size and direction (sampled in `double`), the limit and refusals; every DejaVu Sans glyph at 16 and 200 px with every contour closed.
