#pragma once

#include "text/raster_line.h"

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

namespace text {

// The widest and tallest glyph box drawn, in pixels: a mask of at most 4 MB. Larger text is left to outlines clipped
// to the screen (docs/architecture/rasterizer.md).
inline constexpr std::int32_t maxMaskSide = 2048;

// A glyph's coverage, one byte a pixel (A8), 0 none to 255 full, row after row. left and top place its first pixel
// in whole pixels from the pen position, y down. Kept and refilled by the caller.
struct GlyphMask {
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::vector<std::uint8_t> coverage;
};

// Lines to coverage by signed areas and one running sum a row (font-rs's design, in integers), band by band so its
// sums stay small. Keeps the band's sums between glyphs, so filling allocates nothing once they have grown.
class Rasterizer {
public:
    // The coverage of the shape the lines bound, by the non-zero rule, into mask, refilled; an empty mask for no
    // lines, or for GlyphTooLarge. Lines should close their contours, as flatten's do; others give wrong coverage,
    // never a crash.
    std::expected<void, RasterError> fill(std::span<const RasterLine> lines, GlyphMask& mask);

private:
    std::vector<std::int64_t> cells;
};

} // namespace text
