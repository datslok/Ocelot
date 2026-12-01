#pragma once

#include "base/pixel_buffer.h"
#include "text/glyph_cache.h"
#include "text/glyph_data.h"
#include "text/line_metrics.h"
#include "text/mask_gamma.h"
#include "text/paragraph.h"
#include "text/shaper.h"

#include <cstdint>
#include <span>

// Shaped text drawn into a buffer through the glyph cache (docs/architecture/paragraph.md).
namespace text {

// A face as drawing needs it: the cache's name for it, its glyphs, its em and its line spacing. The glyphs must
// outlive it.
struct DrawnFace {
    FaceId id = 0;
    const GlyphData& glyphs;
    std::uint16_t unitsPerEm = 0;
    FontLineMetrics lineMetrics = {};
};

struct TextStyle {
    float pixelSize = 16;
    base::Pixel color = 0;
};

// A glyph's pen position: quarter pixels across, so all four phases show, and whole pixels down.
struct GlyphPen {
    std::int64_t quarterX = 0;
    std::int32_t y = 0;
};

// One glyph drawn at its pen, clipped to clip: its mask from the cache at the style's size, in the pen's phase.
void drawGlyph(base::PixelBuffer& buffer, std::uint16_t glyph, GlyphPen pen, const DrawnFace& face,
               const TextStyle& style, GlyphCache& cache, const GammaTable& table, base::Rect clip);

/*
 * Glyphs drawn from x along the baseline, in whole pixels: each at its pen position plus its offsets, scaled, rounded
 * to a quarter pixel across, so all four phases show, and to a whole pixel up and down, as Skia places horizontal
 * text.
 */
void drawGlyphRun(base::PixelBuffer& buffer, std::span<const ShapedGlyph> glyphs, const DrawnFace& face,
                  const TextStyle& style, std::int32_t x, std::int32_t baseline, GlyphCache& cache,
                  const MaskGamma& gamma);

// The paragraph's filled lines from left, the first line's top at top, each a line height below the last, its
// baseline the rounded ascent below its top (half-leading is 0 for `line-height: normal`). Hanging glyphs are not
// drawn, nor lines wholly outside the buffer, so the cost grows with the lines seen.
void drawParagraph(base::PixelBuffer& buffer, const Paragraph& paragraph, std::span<const ParagraphLine> lines,
                   const DrawnFace& face, const TextStyle& style, std::int32_t left, std::int32_t top,
                   GlyphCache& cache, const MaskGamma& gamma);

} // namespace text
