# Paragraphs

Covers: `src/text/line_metrics`, `src/text/paragraph`, `src/text/draw_text`

A paragraph of one font laid out in lines and drawn: their height from the font's metrics, their breaks filled greedily, their glyphs through the glyph cache. Why and sources: `docs/research/PARAGRAPH.md`.

## Line metrics (`text/line_metrics.h`)

A line's ascent, descent and height for `line-height: normal`, as browsers on Windows get them.

- **`fontLineMetrics(font)`:** font units, typed as DirectWrite's `DWRITE_FONT_METRICS`, by its rule as Wine reimplements it: with USE_TYPO_METRICS (fsSelection bit 7) the typo values (a descender above the baseline is 0); with no OS/2, hhea's ascender and descender and no gap; else the win values (`usWinDescent` read signed, as some fonts store it) and as gap whatever hhea's ascender, descender and gap reach beyond them, never below 0. Wine's casts are kept, so odd fonts read as DirectWrite reads them.
- **`pixelLineMetrics(metrics, unitsPerEm, size)`:** each part scaled by size / unitsPerEm in `float` (Skia) and rounded alone as Blink: ascent and descent floor(x + 0.5), the gap `lroundf`, the line height their sum. Segoe UI at 16 px: 17 + 4 + 0 = 21, as Chrome. Blink keeps fractions for tiny fonts only in canvas.
- **Checked against Windows:** `platform::directWriteLineMetrics(face)` asks DirectWrite itself (the face made from its file, no simulations); `tests/line_metrics_test.cpp` requires every installed face to match field by field, and tests each branch on built fonts and each rounding by hand.
- **Cost:** a few additions a font and size, nothing kept or allocated.

## Filling lines (`text/paragraph.h`)

`Paragraph(text, shaper, unitsPerEm)` shapes the UTF-16 text once and keeps its glyphs and its break opportunities from `unicode::LineBreaker` (8 bytes a break). `fill(width, size, out)` gives its lines: each a text range, a glyph range and a width in font units.

- **Greedy, as every engine for `text-wrap: wrap`:** the last break whose line fits ends it; a mandatory break always does; a word wider than the line sits on a line of its own and overflows. Every break taken as safe, no reshaping at a line's ends: our shaper marks no unsafe-to-break glyphs yet.
- **What hangs:** spaces and tabs at a line's end (CSS Text 3 §4.1.3) and the characters a mandatory break comes after (UAX #14's BK, CR, LF, NL) stay in the line's text but out of its fit and width; `contentGlyphEnd` marks where its glyphs to draw end. Runs of spaces are not collapsed: that is CSS's white-space processing, phase 3.
- **The fit in font units:** the width becomes width × unitsPerEm / size, so a new width or size refills without shaping again. A size of 0 or less (or NaN) throws: the caller's bug.
- **Cost:** shaping and breaking once, O(n) in the text; a refill one walk over glyphs and breaks, O(n), allocating only the lines; nothing while idle. Text, glyphs (20 bytes each) and breaks are kept for refills.
- **Tests:** `tests/paragraph_test.cpp` on Ahem, every glyph an em: greedy filling, the exact fit and a hundredth of a pixel short, hanging spaces, tabs, CR LF and U+2028, newlines and an empty line, an overlong word, zero width, empty text, each line's glyphs, refills matching fresh fills at other widths and sizes.

## Drawing (`text/draw_text.h`)

A `DrawnFace` is what drawing needs of a face: the glyph cache's `FaceId`, its glyphs, its em and its `FontLineMetrics`. A `TextStyle` is a size in pixels (fractional) and a colour.

- **`drawGlyphRun(buffer, glyphs, face, style, x, baseline, cache, gamma)`:** each glyph at its pen position plus offsets, advances summed in font units and each position rounded once to a quarter pixel across (the glyph cache's phase) and a whole pixel up and down, as Skia places horizontal text; masks from the cache, keyed by the size in 1/64 px, blended by `drawGlyphMask` (`rasterizer.md`). Each glyph goes through `drawGlyph(buffer, glyph, pen, face, style, cache, table, clip)`, a pen in quarter pixels across and whole pixels down, which paint's raster shares (`paint.md`).
- **`drawParagraph(buffer, paragraph, lines, face, style, left, top, cache, gamma)`:** line i's top at top + i × line height, its baseline the rounded ascent below (half-leading is 0 for `line-height: normal`), x from left; glyphs up to `contentGlyphEnd`, so hanging spaces and newlines (Ahem's .notdef for LF) are not drawn. Lines wholly above the buffer are skipped and the first wholly below ends the walk: the cost grows with the lines seen, not the paragraph.
- **Tests:** `tests/draw_text_test.cpp` on Ahem, whose letters fill their squares: lines placed from a corner, a hanging newline left out, only the lines inside the buffer asked of the cache; the `paragraph` reference picture in DejaVu Sans (`testing.md`). `drawGlyphRun`'s placement is checked by `tests/text_line_test.cpp`.
