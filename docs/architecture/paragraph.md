# Paragraphs

Covers: `src/text/line_metrics`, `src/text/paragraph`

A paragraph of one font laid out in lines: their height from the font's metrics, their breaks filled greedily. Why and sources: `docs/research/PARAGRAPH.md`.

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
