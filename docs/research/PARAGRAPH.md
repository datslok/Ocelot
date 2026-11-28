# A first paragraph

Phase 1's milestone: a paragraph in a system font, crisp at any size, wrapped at the window's width. How browsers get a line's height and baseline from the font, fill lines from break opportunities and place glyphs at fractional sizes. Sources fetched unless marked [memory]; Segoe UI's values read from this machine's `C:\Windows\Fonts`.

## Line height for `line-height: normal`

- **Specs:** CSS 2.1 §10.8.2 asks only for "a reasonable value based on the font", suggesting 1.0 to 1.2 ([visudet](https://www.w3.org/TR/CSS21/visudet.html#propdef-line-height)); CSS Inline 3 §5.1 for the used font's metrics, and §3.2.1 recommends OS/2's sTypo values, hhea's when missing ([css-inline-3](https://drafts.csswg.org/css-inline-3/#ascent-descent)). On Windows no browser follows §3.2.1: each takes what DirectWrite gives.
- **DirectWrite's `DWRITE_FONT_METRICS`:** Microsoft's docs give only line spacing = ascent + descent + lineGap ([docs](https://learn.microsoft.com/windows/win32/api/dwrite/ns-dwrite-dwrite_font_metrics)). Wine's reimplementation shows the rule (`opentype_get_font_metrics`, [dlls/dwrite/opentype.c](https://raw.githubusercontent.com/wine-mirror/wine/master/dlls/dwrite/opentype.c)): ascent = usWinAscent, descent = |(int16) usWinDescent|, lineGap = max(0, hhea ascender + |descender| + lineGap − winAscent − winDescent) ("estimated using two sets of ascender/descender values"). With USE_TYPO_METRICS (fsSelection bit 7) sTypoAscender, −sTypoDescender and sTypoLineGap instead; no OS/2, hhea's with a gap of 0. Wine imitating Windows, not Microsoft's code; every number below agrees with it.
- **Chromium:** Skia's `SkScalerContext_DW::generateFontMetrics` ([SkScalerContext_win_dw.cpp](https://raw.githubusercontent.com/google/skia/main/src/ports/SkScalerContext_win_dw.cpp)) scales DirectWrite's three by size / unitsPerEm (`GetMetrics`, design units; GDI-compatible metrics only for aliased text or bitmap strikes). Blink's `FontMetrics::AscentDescentWithHacks` ([font_metrics.cc](https://raw.githubusercontent.com/chromium/chromium/main/third_party/blink/renderer/platform/fonts/font_metrics.cc)) rounds ascent and descent ("designed to match Win32 font metrics exactly"; fractions kept for an ascent under 3 px or ascent + descent under 2 px only with `subpixel_ascent_descent`, which only canvas sets, `canvas_rendering_context_2d_state.cc`: page text always rounds); `SimpleFontData::PlatformInit` ([simple_font_data.cc](https://raw.githubusercontent.com/chromium/chromium/main/third_party/blink/renderer/platform/fonts/simple_font_data.cc)) sets line spacing to `lroundf(ascent) + lroundf(descent) + lroundf(lineGap)`: a whole number of device pixels, each part rounded alone.
- **Firefox:** `gfxDWriteFont::ComputeMetrics` ([gfxDWriteFonts.cpp](https://raw.githubusercontent.com/mozilla/gecko-dev/master/gfx/thebes/gfxDWriteFonts.cpp)) rounds ascent and descent and takes the **ceiling** of the gap; `GetNormalLineHeight` ([ReflowInput.cpp](https://raw.githubusercontent.com/mozilla/gecko-dev/master/layout/generic/ReflowInput.cpp)) is their sum, or 1.2 em when both leadings are 0 [memory].
- **WebKit** (Skia port, `FontBase::platformInit`, [FontSkia.cpp](https://raw.githubusercontent.com/WebKit/WebKit/main/Source/WebCore/platform/graphics/skia/FontSkia.cpp)) as Blink. **Ladybird** ([Font.cpp](https://raw.githubusercontent.com/LadybirdBrowser/ladybird/master/Libraries/LibGfx/Font/Font.cpp)) reads USE_TYPO_METRICS and rounds only for Linux system fonts without it.

Windows' fonts (unitsPerEm 2048; none sets USE_TYPO_METRICS):

| Font | hhea ascender / descender / gap | win ascent / descent | DirectWrite gap | 16 px: ascent + descent + gap |
|---|---|---|---|---|
| Segoe UI | 2210 / −514 / 0 | 2210 / 514 | 0 | 17 + 4 + 0 = **21** (Chrome and Firefox) |
| Arial | 1854 / −434 / 67 | 1854 / 434 | 67 | 14 + 3 + 1 = 18 |
| Calibri | 1536 / −512 / 452 | 1950 / 550 | 0 | 15 + 4 = 19 |
| Georgia | 1878 / −449 / 0 | 1878 / 449 | 0 | 15 + 4 = 19 |
| Consolas | 1521 / −527 / 350 | 1884 / 514 | 0 | |

Segoe UI's unrounded line height is 2724 / 2048 = 1.330 em; at 13.333 px 14 + 3 = 17, at 20 px 22 + 5 = 27. Segoe UI's typo values (1491 / −431, gap 269) go unused. Arial, Calibri and Georgia's 16 px lines are worked out by the rule, not measured in a browser. With display scaling Chromium rounds in device pixels [memory].

## The baseline in a line box

- **Half-leading** (CSS 2.1 §10.8.1, CSS Inline 3 §5.3): L = line-height − (A + D), the ascent side A + L/2, the descent side D + L/2. With `normal` and one font, L is 0: the baseline is the line's top plus the rounded ascent.
- **Chromium:** `InlineBoxState::ComputeTextMetrics` ([inline_box_state.cc](https://raw.githubusercontent.com/chromium/chromium/main/third_party/blink/renderer/core/layout/inline/inline_box_state.cc)) takes the rounded ascent and descent in `LayoutUnit` (1/64 px) and adds the leading; `CalculateLeadingSpace` floors the ascent's half, the rest to the descent [memory]. Line tops add up in 1/64 px, whole pixels while line heights are.
- **Firefox:** ascent and descent rounded to device pixels; lines in app units (60 a CSS px), the baseline snapped to a device pixel when painted [memory].
- **Skia:** horizontal text keeps x in quarter pixels and rounds y to a whole pixel (`SkAxisAlignment::kX`, [SkGlyph.h](https://raw.githubusercontent.com/google/skia/main/src/core/SkGlyph.h)).

## Filling lines

- **Greedy:** every engine fills each line with as much as fits, for the default `text-wrap: wrap`; Chromium's optimal breaking only for `text-wrap: pretty` and `balance` [memory].
- **White space** (CSS Text 3 §4.1, [css-text-3](https://www.w3.org/TR/css-text-3/#white-space-phase-2)): phase I collapses runs of spaces, tabs and newlines to one space before shaping; phase II removes collapsible spaces at a line's start and end, and any left at the end hang. So a line's fit leaves out its trailing space.
- **Chromium shapes once and reshapes at unsafe ends:** `ShapingLineBreaker::ShapeLine` ([shaping_line_breaker.cc](https://raw.githubusercontent.com/chromium/chromium/main/third_party/blink/renderer/platform/fonts/shaping/shaping_line_breaker.cc)) takes the paragraph shaped whole, finds the character at the available width, steps back to the previous break opportunity (on to the next when none fits: an overflowing line), and reshapes only from the last safe offset to the break when HarfBuzz marked it `HB_GLYPH_FLAG_UNSAFE_TO_BREAK` ([hb-buffer.h](https://raw.githubusercontent.com/harfbuzz/harfbuzz/main/src/hb-buffer.h): without the flag "the two sides will represent the exact same result"); the next line's start likewise. Cost: one shape, then each line a search and at most a word reshaped at each end.
- **Firefox sums advances and never reshapes:** `gfxTextRun::BreakAndMeasureText` ([gfxTextRun.cpp](https://raw.githubusercontent.com/mozilla/gecko-dev/master/gfx/thebes/gfxTextRun.cpp)) walks the shaped run, keeping the last break where the width less trailing spaces fits. It shapes word by word through a cache, splitting at spaces unless the font's lookups touch the space glyph [memory], so a break at a space is always safe.
- **A word longer than the line** overflows on a line of its own (`overflow-wrap: normal`: "Lines may break only at allowed break points").
- **Soft hyphen** (U+00AD) is a break under `hyphens: manual`, drawn as a hyphen only where the line breaks.

## Glyphs at fractional sizes

- **Skia:** 4 subpixel positions an axis (`kSubPixelPosLen = 2`), rounding by adding 1/8 then flooring to a quarter (`kSubpixelRound`); horizontal text rounds y whole.
- **Chromium on Windows** turns subpixel positioning on whenever text is anti-aliased, at every size (`FontPlatformData::CreateSkFont`, [font_platform_data_win.cc](https://raw.githubusercontent.com/chromium/chromium/main/third_party/blink/renderer/platform/fonts/win/font_platform_data_win.cc): without anti-aliasing it spaces unevenly). The size is a float, 13.333 px as given; advances are design units × size / unitsPerEm, unhinted. WebRender keeps 4 x offsets too [memory].

## What Ocelot takes

- **Line metrics:** DirectWrite's rule above, each part scaled and rounded as Blink: Segoe UI's 21 px at 16 px, as Chrome. A constant a font and size.
- **Baseline:** the line's top plus the rounded ascent, line tops whole pixels; x in quarter pixels as the glyph cache already draws, y whole.
- **Filling:** shape the paragraph once (font units, so a size change only refills), sum advances between break opportunities, fill greedily, the trailing space left out of the fit, an overlong word overflowing. Every break taken as safe: our shaper makes no unsafe-to-break flags yet, and Latin system fonts' lookups rarely span a space; reshaping at unsafe ends waits for web fonts. Cost: O(n) a paragraph to shape, O(n) to refill on a new width or size, nothing idle.
- **Later:** soft hyphens and `text-wrap` with phase 3's inline layout; LCD anti-aliasing never planned yet.
