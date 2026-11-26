#pragma once

#include "opened_font.h"

#include "base/pixel_buffer.h"
#include "text/glyph_cache.h"
#include "text/mask_gamma.h"

#include <cstdint>
#include <string_view>

namespace test {

// What a line of text is drawn with.
struct TextStyle {
    std::uint32_t pixels = 16;
    base::Pixel color = 0;
};

/*
 * Characters drawn one after another from x along the baseline: each glyph's advance from the font, scaled, its
 * position rounded to a quarter pixel, so all four phases show. No kerning or shaping yet (the roadmap's Latin
 * shaping step): enough for reference pictures of the rasterizer and its blending.
 */
void drawTextLine(base::PixelBuffer& buffer, const OpenedFont& font, text::FaceId face, std::u32string_view text,
                  TextStyle style, std::int32_t x, std::int32_t baseline, text::GlyphCache& cache,
                  const text::MaskGamma& gamma);

} // namespace test
