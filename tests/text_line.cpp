#include "text_line.h"

#include "text/draw_glyph.h"

#include <cmath>

namespace test {

void drawTextLine(base::PixelBuffer& buffer, const OpenedFont& font, text::FaceId face, std::u32string_view text,
                  TextStyle style, std::int32_t x, std::int32_t baseline, text::GlyphCache& cache,
                  const text::MaskGamma& gamma) {
    const text::GammaTable& table = gamma.tableFor(style.color);
    const double quartersPerUnit = 4.0 * style.pixels / font.unitsPerEm();
    // Advances summed in font units and each position rounded once, so rounding does not build up along the line.
    std::int64_t advanceUnits = 0;
    for (char32_t character : text) {
        const std::uint16_t glyph = font.glyph(character);
        const auto quarters = static_cast<std::int64_t>(x) * 4 + std::llround(advanceUnits * quartersPerUnit);
        const text::GlyphKey key = {.face = face,
                                    .size = style.pixels * text::sizeUnitsPerPixel,
                                    .glyph = glyph,
                                    .phase = static_cast<std::uint8_t>(quarters & 3)};
        const text::GlyphMask& mask = cache.mask(key, font.glyphs, font.unitsPerEm());
        text::drawGlyphMask(buffer, mask, static_cast<std::int32_t>(quarters >> 2), baseline, style.color, table);
        advanceUnits += font.glyphs.metrics(glyph).advanceWidth;
    }
}

} // namespace test
