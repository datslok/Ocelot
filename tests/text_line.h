#pragma once

#include "opened_font.h"

#include "base/pixel_buffer.h"
#include "text/draw_text.h"
#include "text/glyph_cache.h"
#include "text/mask_gamma.h"
#include "text/shaper.h"

#include <cstdint>
#include <string_view>

namespace test {

// Text shaped by the font's shaper and drawn from x along the baseline by text::drawGlyphRun.
void drawTextLine(base::PixelBuffer& buffer, const OpenedFont& font, text::Shaper& shaper, text::FaceId face,
                  std::u16string_view text, const text::TextStyle& style, std::int32_t x, std::int32_t baseline,
                  text::GlyphCache& cache, const text::MaskGamma& gamma);

} // namespace test
