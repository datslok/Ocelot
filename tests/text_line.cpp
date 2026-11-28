#include "text_line.h"

#include <vector>

namespace test {

void drawTextLine(base::PixelBuffer& buffer, const OpenedFont& font, text::Shaper& shaper, text::FaceId face,
                  std::u16string_view text, const text::TextStyle& style, std::int32_t x, std::int32_t baseline,
                  text::GlyphCache& cache, const text::MaskGamma& gamma) {
    std::vector<text::ShapedGlyph> glyphs;
    shaper.shape(text, glyphs);
    const text::DrawnFace drawn = {.id = face, .glyphs = font.glyphs, .unitsPerEm = font.unitsPerEm()};
    text::drawGlyphRun(buffer, glyphs, drawn, style, x, baseline, cache, gamma);
}

} // namespace test
