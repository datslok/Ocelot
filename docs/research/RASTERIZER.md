# Glyph rasterizer and glyph cache

How shipped engines turn glyph outlines into anti-aliased pixels, blend them, and cache them; what GameEngine has that helps; the options for Ocelot. Read on Nov 26, 2026. Marked **[inf]**: a reading of the cited source, not something it states; **[unverified]**: from a secondary source only.

## Who rasterizes glyphs in shipped browsers

- **Chrome:** the platform's scaler: DirectWrite on Windows, CoreText on macOS; on Linux, Android and ChromeOS FreeType, replaced step by step by Fontations/Skrifa (Rust): web fonts from Chrome 133, system fonts on Linux and Android from 136, FreeType gone from Blink in 145 ([Chrome blog](https://developer.chrome.com/blog/memory-safety-fonts)). Skrifa gives outlines, so Skia's own path filler likely makes the masks [unverified].
- **Firefox and Servo:** WebRender's `wr_glyph_rasterizer` calls DirectWrite `GlyphRunAnalysis` on Windows, FreeType on Linux, CoreText on macOS; grayscale on Windows is the G channel of the ClearType 3×1 texture, "closest to D2D"; glyphs rasterized in parallel batches of 32, only when at least 8 wait ([font.rs](https://raw.githubusercontent.com/servo/webrender/main/wr_glyph_rasterizer/src/platform/windows/font.rs)).
- **Ladybird:** paints through Skia now. Before, LibGfx's own `EdgeFlagPathRasterizer` (2023): scanline edge flags, 8, 16 or 32 samples a pixel at N-rooks offsets, non-zero by an `i8` winding count per sample ([EdgeFlagPathRasterizer.h](https://raw.githubusercontent.com/SerenityOS/serenity/master/Userland/Libraries/LibGfx/EdgeFlagPathRasterizer.h)).

## How outlines become coverage

- **FreeType "smooth"** ([ftgrays.c](https://raw.githubusercontent.com/freetype/freetype/master/src/smooth/ftgrays.c)): "the exact coverage of the outline on each pixel cell by straight segments", one pass, no floats (credited to Levien's LibArt).
  - Each touched pixel is a cell `{x, cover, area, next}` in a list per row; the row sweep adds `cover × 2 × ONE_PIXEL` and subtracts the cell's `area`.
  - `PIXEL_BITS 8`: 24.8 fixed point (input 26.6, scaled up). 256 levels: `area >> (PIXEL_BITS × 2 + 1 − 8)`; non-zero clamps to 255, even-odd folds at 256. Runs up to 7 px written bytewise, longer by `memset`.
  - Memory: a 16384-byte pool (`FT_RENDER_POOL_SIZE`, about 680 cells) on the stack, the heap past `(w + h) × 10` cells; on overflow the band height halves (up to 32 bands), and at height 0 the glyph fails.
  - SSE2 tries were slower than scalar code (its comments).
- **font-rs** (Levien, 2016; [raster.rs](https://github.com/raphlinus/font-rs/blob/master/src/raster.rs)): a dense float buffer, 4 bytes a pixel; each line adds signed area deltas (`a[x] += d − d × xmf`); one prefix sum over the whole buffer; coverage `min(|sum|, 1) × 255`, the sum by SSE3. Over 4× FreeType 2.6.5 at 12 px, about 7.6× at large sizes, with SIMD [unverified: a summary of the Medium post, which refused us]. No hinting, CFF or LCD ([bug 1291447](https://bugzilla.mozilla.org/show_bug.cgi?id=1291447)).
- **FreeType's "dense"**, a font-rs port with SIMD (summer of code 2022–23), never left its branches ([commit list](https://lists.gnu.org/archive/html/freetype-commit/2022-07/msg00167.html)). Its review: faster than smooth "only in a small range of sizes, and only with SIMD"; on arm64 without SIMD, FreeType won every case; only the SIMD idea "seems worth considering" ([freetype-devel](https://lists.gnu.org/archive/html/freetype-devel/2023-08/msg00016.html)).
- **stb_truetype v2** ([stb_truetype.h](https://raw.githubusercontent.com/nothings/stb/master/stb_truetype.h)): float signed areas per edge, `|k| × 255 + 0.5` capped; more precise than v1 "except where shapes overlap, where it overestimates the AA pixel coverage"; v1 about 15% slower. "DO NOT USE THIS ON UNTRUSTED FONT FILES": no offset checks.
- **Skia:** analytic AA (`SkScan_AAAPath`) puts scanlines at whole rows, edge ends and crossings: about 3 + H lines for a triangle against 4H for 16× supersampling; current `SkScan_AntiPath` calls it directly ([AAAPath](https://skia.googlesource.com/skia/+/main/src/core/SkScan_AAAPath.cpp), [AntiPath](https://raw.githubusercontent.com/google/skia/main/src/core/SkScan_AntiPath.cpp)).
- **tiny-skia:** Skia's older supersampler, `SUPERSAMPLE_SHIFT = 2` (4×4 = 16 samples), analytic AA a TODO; 20 to 100% slower than Skia on x86-64; about 14k lines, 200 KiB ([path_aa.rs](https://raw.githubusercontent.com/linebender/tiny-skia/main/src/scan/path_aa.rs), [README](https://github.com/linebender/tiny-skia)).
- **zeno** (swash): ftgrays' cells again, `PIXEL_BITS 8`, both fill rules ([raster.rs](https://raw.githubusercontent.com/dfrg/zeno/main/src/raster.rs)). **fontdue:** a font-rs fork, rewritten; claims "fastest", charts only ([fontdue](https://github.com/mooman219/fontdue)); FreeType's review above disputes it. **vello_cpu:** "sparse strips" 4 or 8 px high, solid interiors cost only setup, SIMD, alpha quality ([sparse_strips](https://skia.googlesource.com/external/github.com/linebender/vello/+/refs/heads/main/sparse_strips)).
- **Speed:** no primary source gives microseconds a glyph at 12 to 16 px. A cached glyph is drawn once per (glyph, size, phase), so rasterizing matters at first paint and on zoom [inf].

## Overlapping contours

- **Area accumulation is not true non-zero:** it sums every edge's signed area and takes `|sum|` clamped to 1. Inside, winding 2 clamps to full; but in a pixel two same-direction edges both cross, it adds both areas instead of their union, so the pixel comes out too dark. Holes (opposite winding) come out right. stb and Pathfinder ([2017 post](https://pcwalton.github.io/_posts/2017-02-14-pathfinder.html)) name it as a known flaw.
- **FreeType's answer** ([ftsmooth.c](https://raw.githubusercontent.com/freetype/freetype/master/src/smooth/ftsmooth.c)): when the glyph sets `FT_OUTLINE_OVERLAP` (from glyf's `OVERLAP_SIMPLE` 0x40 and `OVERLAP_COMPOUND` 0x0400), the outline is rendered 4× larger each way, 16 samples, and spans averaged back, 256 clamped to 255.
- **Measured on this machine** (fontTools over 166 glyf faces, 1446097 glyphs): 72 simple glyphs set `OVERLAP_SIMPLE`, 12 composites set `OVERLAP_COMPOUND`, in 4 faces (Leelawadee UI's three, Sans Serif Collection). Variable web fonts keep their overlaps and set the flag [inf], so it matters from phase 4's web fonts.

## Flattening curves

- **FreeType:** a quadratic is one line when its control point is within 1/4 px; otherwise its deviation is quartered by each halving until within 1/4 px, then the pieces are emitted by 64-bit forward differences. Cubics bisect on a stack of 49 points until their second differences are within 1/2 px.
- **stb:** 0.35 px by the midpoint's squared distance, at most 16 deep. **font-rs:** a count per curve, `1 + ⌊(3 × dev²)^¼⌋`, a line under `dev² < 0.333`.
- **Levien 2019** ([flatten-quadbez](https://raphlinus.github.io/graphics/curves/2019/12/23/flatten-quadbez.html)): maps the quadratic onto y = x², counts segments by an integral approximated by `x / (0.33 + (0.67⁴ + x²/4)^¼)`; error spread evenly, near the fewest segments, the count known before allocating; cubics turned into quadratics first.

## Hinting and subpixel positioning

- **Chrome on Linux** ([font_render_params_linux.cc](https://chromium.googlesource.com/chromium/src/+/e9b1018/ui/gfx/font_render_params_linux.cc)): slight hinting by default; above a device scale of 1, subpixel positioning on and hinting forced off. FreeType's "slight" snaps only vertically, keeping spacing ([text rendering](https://freetype.org/freetype2/docs/hinting/text-rendering-general.html)).
- **Firefox on Windows:** DirectWrite `CLEARTYPE_NATURAL_SYMMETRIC` (or NATURAL), GDI_CLASSIC for embedded bitmaps or when forced (font.rs above).
- **Phases:** Skia keeps 4 subpixel positions per axis, 2 bits (`kSubPixelPosLen`, [SkGlyph.h](https://raw.githubusercontent.com/google/skia/main/src/core/SkGlyph.h)); WebRender the same, Zero to ThreeQuarters, "Skia quantizes subpixel offsets into 1/4" ([rasterizer.rs](https://raw.githubusercontent.com/servo/webrender/main/wr_glyph_rasterizer/src/rasterizer.rs)). Horizontal text takes x phases only, the baseline on whole pixels [inf].

## Gamma, contrast and stem darkening

- **Linear blending** (FreeType's text rendering page above): 50% coverage needs about 186, not 128, on an sRGB screen. Blended in sRGB values, dark-on-light text looks "blotchy", light-on-dark "frail"; blended linearly, glyphs thin out, which stem darkening makes up for.
- **FreeType's stem darkening** ([properties](https://freetype.org/freetype2/docs/reference/ft2-properties.html)): on by default for CFF; stems up to 0.5 px gain 0.4 px, 1 and 1.667 px gain 0.275 px, 2.333 px and wider nothing; only with linear blending.
- **Skia in Chrome** ([BUILD.gn](https://chromium.googlesource.com/chromium/src/+/80.0.3987.132/skia/BUILD.gn)): a lookup table bends coverage by the text's luminance; Linux `SK_GAMMA_EXPONENT=1.2`, `SK_GAMMA_CONTRAST=0.2` ("to approximate the system browser"), Android 1.4 and 0, macOS sRGB and 0, Windows sRGB with contrast 1.0 since 2017 ([review](https://codereview.chromium.org/2674883002/diff/1/skia/BUILD.gn)).
- **DirectWrite** in WebRender: gamma 1.8 ("Default DWrite gamma"), contrast 100, ClearType level 100, a gamma table per pair ([font.rs](https://raw.githubusercontent.com/servo/webrender/main/webrender_api/src/font.rs)); Microsoft gives only the ranges ([IDWriteRenderingParams](https://learn.microsoft.com/windows/win32/api/dwrite/nn-dwrite-idwriterenderingparams)).
- **Away from LCD (subpixel) AA:** macOS Mojave dropped it, and WebKit then its "memory-hungry" glyph mask formats ([r239306](https://trac.webkit.org/r239306)); Windows keeps ClearType. LCD masks are 3× larger and need a known opaque background.
- **Dark by default here:** the three ways weigh light-on-dark and dark-on-light differently, so both need reference pictures and an eye.

## Skia's mask gamma, step by step

Read Nov 26, 2026: [SkMaskGamma.cpp](https://raw.githubusercontent.com/google/skia/main/src/core/SkMaskGamma.cpp), [SkMaskGamma.h](https://raw.githubusercontent.com/google/skia/main/src/core/SkMaskGamma.h), [SkScalerContext.h](https://raw.githubusercontent.com/google/skia/main/src/core/SkScalerContext.h) and `.cpp`, [SkColorData.h](https://raw.githubusercontent.com/google/skia/main/src/core/SkColorData.h), [SkTypes.h](https://raw.githubusercontent.com/google/skia/main/include/core/SkTypes.h), Chromium's [skia/BUILD.gn](https://raw.githubusercontent.com/chromium/chromium/main/skia/BUILD.gn) and [font_util_win.cc](https://raw.githubusercontent.com/chromium/chromium/main/ui/gfx/font_util_win.cc).

- **Tables:** `SkTMaskGamma<3, 3, 3>`, so 8 tables of 256 bytes; 2 bits made Chrome's UI "too green". Table i is built for the luminance i's 3 bits repeated to 8 (`sk_t_scale255`: 1 gives 36, 7 gives 255).
- **Building one** (`SkTMaskGamma_build_correcting_lut`), in `float`: src = lum / 255, its linear `linSrc`; the background guessed as dst = 1 − src, its linear `linDst`; contrast × linDst (fading to 0 as text nears white). Each coverage a = i / 255 gets a + (1 − a) × contrast × a; then out = encode(linSrc × a + (1 − a) × linDst), and the entry is round(255 × (out − dst) / (src − dst)), undoing the plain mix the blit will do. When |src − dst| < 1/256 (mid grey), only the contrast is applied.
- **Curves:** gamma 0 is the sRGB curve, 1 linear, else a power. Rounding is floor(x + 0.5); the byte is cast unclamped (only asserted).
- **Settings kept coarse:** gamma in 1/64 (truncated), contrast in 1/255 (rounded); gamma 1 with contrast 0 skips the tables.
- **A8 text's luminance:** `(r × 54 + g × 183 + b × 19) >> 8` (BT.709 in 1.8 fixed point); its top 3 bits pick the table. Each coverage byte becomes `table[coverage]`, then a plain mix on the encoded bytes.
- **Defaults:** Skia's are sRGB with contrast 0.5; Chromium on Windows sRGB with contrast 1.0, Linux 1.2 and 0.2, Android 1.4 and 0, macOS sRGB and 0. Chromium on Windows reads DirectWrite's gamma and contrast only when the user has set them in the registry (behind a feature flag), as DirectWrite's defaults do not match Skia's.

## Glyph caches

- **Skia's strike cache** ([SkStrikeCache.h](https://raw.githubusercontent.com/google/skia/main/src/core/SkStrikeCache.h)): 2 MiB and 2048 strikes by default; a strike is one (font, size, matrix, flags), found by a hashed descriptor; least recently used out first, at least 25% at a time ("no small purges!"). Within a strike, a glyph is its 16-bit id plus 2 + 2 phase bits; images in an arena.
- **Chrome:** `--skia-font-cache-limit-mb`; 1 MB on low-end Android, 8 MB otherwise ([skia_utils.cc](https://chromium.googlesource.com/chromium/src.git/+/69.0.3457.2/content/common/skia_utils.cc)); the GPU glyph atlas 2048 × 1024 × 4 = 8 MiB, 2 MiB on low-end ([skia_limits.cc](https://chromium.googlesource.com/chromium/src/+/269c1c5befe84b6264571855ea2991990b51cdab/gpu/config/skia_limits.cc)).
- **Too big to cache:** Skia draws glyphs past 256 px a side as paths (`kSkSideTooBigForAtlas`); WebRender's limit is 320 px ("Windows may have trouble above this").
- **WebRender's atlas** ([texture_cache.rs](https://raw.githubusercontent.com/servo/webrender/main/webrender/src/texture_cache.rs)): 2048² Alpha8 and colour textures, shelf packing in 2 columns, 4 × 8 alignment; eviction past 2/3 full, of entries unused for N frames (400, 200, 100 … 1 as memory tightens), at most 32 a frame. Shelf allocator: [etagere](https://github.com/nical/etagere).
- **Sizes [inf]:** a 16 px Latin mask is about 10 × 16 = 160 bytes plus about 40 of bookkeeping, so 2 MiB holds about 10000 glyphs: 4 phases × 100 glyphs × 5 sizes × 3 faces is 6000.

## Determinism

- FreeType is integer throughout (24.8, divisions by reciprocal multiply): the same bits on every machine. font-rs, stb and Skia's scan code use floats.
- Floats repeat only with a fixed order of operations, no fast-math and no fused multiply-add: GCC defaults to `-ffp-contract=fast` outside strict ISO modes ([GCC](https://gcc.gnu.org/onlinedocs/gcc/Optimize-Options.html)). A SIMD prefix sum adds in another order than a scalar one, so floats there differ by path; integers do not.

## From GameEngine (`E:\Code\GameEngine`)

No font engine or anti-aliased rasterizer: its CPU triangle filler (`src/render/software/`) samples pixel corners with no fill rule or coverage; its texts are stroke and block fonts. What helps:

- **Hot files at `-O2` in debug:** per-file overrides in its makefile (cloth, BC7, sky bake), each with its measured reason ("31 ms a tick against 8.3"); its tests also run in release, for bugs only `-O2` shows. In CMake: a source file's `COMPILE_OPTIONS`.
- **`core/srgb`** (63 lines): the exact sRGB curve both ways, a test that all 256 bytes survive the round trip; it calls `std::pow` every time, so tables are needed for text.
- **`core/image_compare`** (118 lines): per-channel step differences, a tolerance and share, a heatmap (equal, within, beyond); a missing reference fails.
- **`core/hash.h`:** FNV-1a 64, hashing structs field by field, since padding bytes hold anything: for cache keys.
- **A blending lesson** (`overlay_composite.cpp`): undo premultiplied alpha before decoding sRGB, or every anti-aliased edge darkens; an 8-bit colour over an 8-bit alpha can round past 1, so cap it.
- **`-ffp-contract=off`** on three files, so GCC never fuses a multiply and an add.
- **The shadow atlas,** a lesson: placements kept stable across frames; repacked whole when too scattered. Its power-of-two buddy squares waste too much for glyphs.

## Options for Ocelot

| | A: sparse cells | B: dense floats | C: dense integers | D: supersampling |
|---|---|---|---|---|
| Like | FreeType smooth, zeno | font-rs, fontdue | font-rs in fixed point | tiny-skia, Ladybird's EdgeFlag |
| Levels | 256 | 256 | 256 | 17 at 4 × 4 |
| Overlaps | 4 × 4 fallback for flagged glyphs | too dark at crossings | 4 × 4 fallback | always exact |
| Same bits everywhere | yes | only with strict float rules | yes, SIMD too | yes |
| Code [inf] | 1000 to 1500 lines | about 300 | about 400 | medium |
| Cost grows with | edge cells | the glyph's box | the glyph's box | box × samples |

- **Cost, any of them:** nothing idle; rasterizing only for new (glyph, size, phase) entries; the cache bounded by its budget, droppable when hidden (`LIGHTWEIGHT.md`). A mask in A8: 1 byte a pixel. C's buffer: 4 bytes a pixel of the glyph's box while drawing (1.6 KB at 20 × 20), past the cache limit bounded by the visible area.

## What Ocelot takes (the user's picks)

- **Option C, dense integers:** font-rs's buffer and one running sum, in fixed point, so the same bits come out everywhere, SIMD later included. Curves split into lines by FreeType's rule (a bend within 1/4 px, so each line within 1/16 px of its curve), in integers.
- **Overlaps later:** glyphs flagged `OVERLAP_SIMPLE` or `OVERLAP_COMPOUND` drawn 4 × 4 as FreeType does, on the roadmap with phase 4's web fonts; until then they come out slightly dark where contours cross.
- **No hinting; 4 horizontal phases,** the baseline on whole pixels, as Skia and WebRender. Small text at 100% scale may look softer than DirectWrite's.
- **Blending as Skia:** a table bending coverage by the text's luminance, gamma and contrast in the text settings, tuned by eye against Chrome in dark and light. The user's picks: Skia's 8 tables, Chromium on Windows' defaults (sRGB, contrast 1.0), Skia's luminance weights; references read back by a test-only reader of our own PNGs until the PNG decoder exists.
- **A cache as Skia's:** keyed by face, size, glyph and phase; A8 masks; least recently used out first, at least 25% at a time; a 2 MiB budget as a setting; glyphs past 256 px not cached; dropped when hidden.
- **From GameEngine:** `srgb` with tables, `image_compare`, FNV-1a, and `-O2` on the rasterizer's files in debug (a source file's `COMPILE_OPTIONS`).
- **Tests:** an exact per-pixel area oracle in the tests (each contour clipped against each pixel, on the lines `flatten` made, so no second flattening), Ahem's squares at fractional offsets, total coverage equal to the outline's area.
