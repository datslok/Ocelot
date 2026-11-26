#pragma once

#include "opened_font.h"

#include "base/pixel_buffer.h"
#include "text/glyph_cache.h"
#include "text/mask_gamma.h"
#include "text/shaper.h"

#include <cstdint>
#include <string_view>

namespace test {

// What a line of text is drawn with.
struct TextStyle {
    std::uint32_t pixels = 16;
    base::Pixel color = 0;
};

/*
 * Text shaped by the font's shaper and drawn from x along the baseline: each glyph at its pen position plus its
 * offsets, scaled, rounded to a quarter pixel across, so all four phases show, and to a whole pixel up and down.
 */
void drawTextLine(base::PixelBuffer& buffer, const OpenedFont& font, text::Shaper& shaper, text::FaceId face,
                  std::u16string_view text, TextStyle style, std::int32_t x, std::int32_t baseline,
                  text::GlyphCache& cache, const text::MaskGamma& gamma);

} // namespace test
