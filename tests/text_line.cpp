#include "text_line.h"

#include "text/draw_glyph.h"

#include <cmath>
#include <vector>

namespace test {

void drawTextLine(base::PixelBuffer& buffer, const OpenedFont& font, text::Shaper& shaper, text::FaceId face,
                  std::u16string_view text, TextStyle style, std::int32_t x, std::int32_t baseline,
                  text::GlyphCache& cache, const text::MaskGamma& gamma) {
    const text::GammaTable& table = gamma.tableFor(style.color);
    const double quartersPerUnit = 4.0 * style.pixels / font.unitsPerEm();
    std::vector<text::ShapedGlyph> glyphs;
    shaper.shape(text, glyphs);
    // Advances summed in font units and each position rounded once, so rounding does not build up along the line.
    std::int64_t penUnits = 0;
    for (const text::ShapedGlyph& shaped : glyphs) {
        const auto quarters =
            static_cast<std::int64_t>(x) * 4 + std::llround((penUnits + shaped.xOffset) * quartersPerUnit);
        // Font units go up, the buffer's rows down.
        const auto rise = static_cast<std::int32_t>(std::llround(shaped.yOffset * quartersPerUnit / 4));
        const text::GlyphKey key = {.face = face,
                                    .size = style.pixels * text::sizeUnitsPerPixel,
                                    .glyph = shaped.glyph,
                                    .phase = static_cast<std::uint8_t>(quarters & 3)};
        const text::GlyphMask& mask = cache.mask(key, font.glyphs, font.unitsPerEm());
        text::drawGlyphMask(buffer, mask, static_cast<std::int32_t>(quarters >> 2), baseline - rise, style.color,
                            table);
        penUnits += shaped.xAdvance;
    }
}

} // namespace test
