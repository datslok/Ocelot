#include "text/draw_text.h"

#include "text/draw_glyph.h"

#include <cmath>

namespace text {

void drawGlyph(base::PixelBuffer& buffer, std::uint16_t glyph, GlyphPen pen, const DrawnFace& face,
               const TextStyle& style, GlyphCache& cache, const GammaTable& table, base::Rect clip) {
    // Sizes a hair apart share masks (GlyphKey).
    const auto size = static_cast<std::uint32_t>(std::lround(style.pixelSize * sizeUnitsPerPixel));
    const GlyphKey key = {
        .face = face.id, .size = size, .glyph = glyph, .phase = static_cast<std::uint8_t>(pen.quarterX & 3)};
    const GlyphMask& mask = cache.mask(key, face.glyphs, face.unitsPerEm);
    drawGlyphMask(buffer, mask, static_cast<std::int32_t>(pen.quarterX >> 2), pen.y, style.color, table, clip);
}

void drawGlyphRun(base::PixelBuffer& buffer, std::span<const ShapedGlyph> glyphs, const DrawnFace& face,
                  const TextStyle& style, std::int32_t x, std::int32_t baseline, GlyphCache& cache,
                  const MaskGamma& gamma) {
    const GammaTable& table = gamma.tableFor(style.color);
    const double quartersPerUnit = 4.0 * style.pixelSize / face.unitsPerEm;
    // Advances summed in font units and each position rounded once, so rounding does not build up along the line.
    std::int64_t penUnits = 0;
    for (const ShapedGlyph& shaped : glyphs) {
        const auto quarters =
            static_cast<std::int64_t>(x) * 4 + std::llround((penUnits + shaped.xOffset) * quartersPerUnit);
        // Font units go up, the buffer's rows down.
        const auto rise = static_cast<std::int32_t>(std::llround(shaped.yOffset * quartersPerUnit / 4));
        drawGlyph(buffer, shaped.glyph, {.quarterX = quarters, .y = baseline - rise}, face, style, cache, table,
                  buffer.bounds());
        penUnits += shaped.xAdvance;
    }
}

void drawParagraph(base::PixelBuffer& buffer, const Paragraph& paragraph, std::span<const ParagraphLine> lines,
                   const DrawnFace& face, const TextStyle& style, std::int32_t left, std::int32_t top,
                   GlyphCache& cache, const MaskGamma& gamma) {
    const PixelLineMetrics metrics = pixelLineMetrics(face.lineMetrics, face.unitsPerEm, style.pixelSize);
    const auto glyphs = paragraph.glyphs();
    std::int64_t lineTop = top;
    for (const ParagraphLine& line : lines) {
        if (lineTop >= buffer.height()) {
            return;
        }
        if (lineTop + metrics.lineHeight > 0) {
            drawGlyphRun(buffer, glyphs.subspan(line.glyphStart, line.contentGlyphEnd - line.glyphStart), face, style,
                         left, static_cast<std::int32_t>(lineTop + metrics.ascent), cache, gamma);
        }
        lineTop += metrics.lineHeight;
    }
}

} // namespace text
