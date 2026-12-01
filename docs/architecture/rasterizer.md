# Glyph rasterizer

Covers: `src/text/raster_line`, `src/text/flatten`, `src/text/rasterizer`, `src/text/glyph_cache`, `src/text/mask_gamma`, `src/text/draw_glyph`, `src/text/text_settings`, `tests/exact_coverage`, `benchmarks/`

Glyph outlines to anti-aliased masks: curves to lines, then coverage, kept in a cache, bent for blending, drawn into the picture. Reading the outlines: `text.md`. How other engines rasterize, and why this design: `docs/research/RASTERIZER.md`.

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

## Gamma and contrast (`text/mask_gamma.h`)

A plain mix of text and background bytes by coverage looks wrong on sRGB screens (light text on dark thin, dark on light blotchy). `MaskGamma` holds Skia's tables, each coverage byte bent before the plain mix so it looks as a mix in linear light would, with a contrast boost: one lookup a pixel when drawing (`docs/research/RASTERIZER.md`, "Skia's mask gamma").

- **8 tables of 256 bytes** (Skia's `SkTMaskGamma<3, 3, 3>`): `tableFor(color)` picks by the text's luminance (`luminanceOf`, `(r × 54 + g × 183 + b × 19) >> 8`), its top 3 bits.
- **Each table,** in Skia's order: the background guessed as the text's opposite luminance, the contrast tapered by that background's linear value, the mix in linear light, then the coverage a plain mix of the encoded bytes needs to match it; in `float` as Skia, rounded to the nearest.
- **Settings:** `text.gamma` (0 the sRGB curve from `base/srgb.h`, else a power below 4) and `text.contrast` (0 to 1); Chromium's Windows values, 0 and 1, by default, to be tuned by eye. Kept in Skia's steps (gamma 1/64 truncated, contrast 1/255 rounded), so equal settings give Skia's very tables. Gamma 1 without contrast is a plain mix. Out of range throws `std::invalid_argument`.
- **Cost:** 2 KB, built when the settings change (8 × 256 `pow` calls); nothing idle.

## Drawing a glyph (`text/draw_glyph.h`)

`drawGlyphMask(buffer, mask, penX, penY, color, table)` draws a mask at its pen position in whole pixels, its `left` and `top` from there, into the pixel buffer.

- **Each pixel:** its coverage through the text's table (`MaskGamma::tableFor(color)`), then `(text × coverage + background × (255 − coverage) + 127) / 255` per channel: 0 keeps the background, 255 gives the colour exactly. Skia's blitters approximate the division by 255 with `(coverage + 1) >> 8`; the tables assume the exact mix.
- **Clipped** to the buffer in 64 bits, as pen positions come from layout, and to a `clip` rect when one is given (a repainted damaged rect: a glyph across its edge is not mixed in twice outside it); rows go through `changeRow`, so the clipped box is the damage. A mask whose bytes do not match its size throws `std::invalid_argument`.
- **Cost:** one lookup and three mixes a pixel of the clipped box.

## Speed (`benchmarks/glyph_benchmark.cpp`)

`ninja -C build/release bench-glyphs` times each stage over every glyph of DejaVu Sans and Segoe UI at 12, 16, 24 and 48 px in all four phases, the median of 5 rounds, in microseconds a glyph; a checksum of the work is printed so none is optimised away, and both builds print the same one. A measuring tool, outside the tests, as timings differ every run.

| At 16 px (12 to 48 px) | Release `-O2` | Debug `-O0` |
|---|---|---|
| Outline read, once a glyph | 0.64 to 0.70 | 3.9 to 4.3 |
| Flatten | 0.75 to 0.97 | 3.9 to 5.1 |
| Fill | 0.83 (0.66 to 2.47) | 6.3 (5.2 to 14.4) |
| Blend, every draw | 0.53 (0.29 to 3.18) | 4.0 (2.5 to 24.4) |
| Cache hit | 0.025 | 0.17 |

- **A miss** costs microseconds, debug about six times release, and a first paint of a screen's distinct glyphs milliseconds (numbers: `docs/BUILDLOG.md`, `glyph-rasterizer` and `phase-1-docs-review`). Debug draws fast enough, so no file is built at `-O2` in debug (GameEngine's per-file override is kept for a need measured), and the rasterizer stays debuggable.
- **Blending** is per draw, not cached: its cost grows with the glyphs drawn (numbers: `docs/BUILDLOG.md`, `phase-1-docs-review`); damage limits a repaint to what changed.

## Tests (`tests/flatten_test.cpp`, `tests/rasterizer_test.cpp`, `tests/glyph_cache_test.cpp`, `tests/mask_gamma_test.cpp`, `tests/draw_glyph_test.cpp`)

- **Flattening:** placing (scale, flip, phase, rounding), closing, the line count at each edge of the rule, points on the curve, every line within the bound on curves of every size and direction (sampled in `double`), the limit and refusals; every DejaVu Sans glyph at 16 and 200 px with every contour closed.
- **Coverage:** exact bytes worked out by hand (fractions of pixels, half a pixel, the box left of and above the pen, holes and both windings, a rectangle over three bands, Ahem's square at a quarter-pixel phase), the limits, hostile lines (2000 random ones, a rectangle 100000 times over).
- **The oracle** (`tests/exact_coverage.h`): each contour clipped against each pixel's square (Sutherland and Hodgman) in `double`, signed areas added, their size; another way to the same meaning, on the very lines `flatten` made. DejaVu Sans' Latin letters and digits at 9 and 16 px in all four phases, some at 33.3 and 100 px, and a slanted edge across bands, each pixel within one level of it (crossings rounded to subpixels move an edge by under 1/256 px).
- **The cache:** a miss then a hit giving the rasterizer's own bytes; size and phase drawn as the key says (10.5 px, half a pixel right); each part of the key its own entry; the least recently used out first, two at once where one would do; the budget never passed over 338 DejaVu glyphs; Ahem's glyph 0 kept at exactly 256 px tall and not at 257; masks past the budget drawn, not kept; refusals kept empty; `clear`, `setBudget`, and a bad phase or em refused. FNV-1a against its authors' test vectors (`tests/hash_test.cpp`).
- **Gamma:** the sRGB curve's known values and every byte's round trip; luminance of white, black and the primaries; the table each colour picks; entries worked out by hand (white and black text at half coverage, with and without contrast, a power of 2); six entries of all eight Chromium-on-Windows tables against Skia's formula in Python; gamma 1 without contrast unchanged; Skia's coarse steps; settings out of range refused.
- **Drawing:** white on #121212 and black on white at half coverage worked out by hand through the tables; each channel's mix and its rounding; no and full coverage exact; the mask placed from the pen; clipping at every corner with its damage; masks wholly outside, empty, or past the int range drawing nothing; malformed masks refused.
