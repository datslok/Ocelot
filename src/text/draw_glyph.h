#pragma once

#include "base/pixel_buffer.h"
#include "text/mask_gamma.h"
#include "text/rasterizer.h"

#include <cstdint>

namespace text {

/*
 * The glyph's mask drawn into the buffer in a colour, its pen position in whole pixels, clipped to the buffer: each
 * coverage byte bent by the text's gamma table (MaskGamma::tableFor), then a plain mix of the colour and the pixel
 * there, channel by channel. Only the clipped box is changed and recorded as damage. A mask whose coverage does not
 * match its size throws std::invalid_argument.
 */
void drawGlyphMask(base::PixelBuffer& buffer, const GlyphMask& mask, std::int32_t penX, std::int32_t penY,
                   base::Pixel color, const GammaTable& table);

} // namespace text
