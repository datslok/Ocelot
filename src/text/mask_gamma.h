#pragma once

#include "base/pixel_buffer.h"

#include <array>
#include <cstdint>

namespace text {

// Skia's SkTMaskGamma<3, 3, 3>: the text colour's luminance in 3 bits picks one of 8 tables (2 bits made Chrome's UI
// "too green").
inline constexpr int luminanceBits = 3;
inline constexpr int gammaTableCount = 1 << luminanceBits;

using GammaTable = std::array<std::uint8_t, 256>;

// A colour's luminance as Skia's SkComputeLuminance: BT.709's weights in 1.8 fixed point, summing to 256.
std::uint8_t luminanceOf(base::Pixel color);

/*
 * Tables that bend glyph coverage before a plain mix of text and background bytes, so the mix looks as one in linear
 * light would, plus a contrast boost: Skia's mask gamma (docs/research/RASTERIZER.md, "Skia's mask gamma"). Built
 * once, when the settings change; drawing looks up one byte a pixel.
 */
class MaskGamma {
public:
    // gamma 0 is the sRGB curve, otherwise a power in [0, 4); contrast in [0, 1]. Both are kept as coarsely as
    // Skia's (1/64 and 1/255), so the same settings give Skia's very tables.
    MaskGamma(double gamma, double contrast);

    // The table for text of this colour.
    const GammaTable& tableFor(base::Pixel color) const {
        return tables[luminanceOf(color) >> (8 - luminanceBits)];
    }

    const GammaTable& table(int index) const {
        return tables.at(index);
    }

private:
    std::array<GammaTable, gammaTableCount> tables;
};

} // namespace text
