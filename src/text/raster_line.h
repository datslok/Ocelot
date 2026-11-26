#pragma once

#include <cstdint>

namespace text {

// Rasterizing works in 1/256 of a pixel, 24.8 fixed point as FreeType's (PIXEL_BITS 8): 256 steps a pixel for 256
// levels of coverage, and integer arithmetic gives the same bits on every machine (docs/research/RASTERIZER.md).
inline constexpr std::int32_t subpixelsPerPixel = 256;

// The largest coordinate, in subpixels either way: 32768 pixels. It keeps every product the flattening and the
// coverage sums form inside 64 bits; larger glyphs are refused.
inline constexpr std::int64_t maxRasterCoordinate = std::int64_t{1} << 23;

// A position in subpixels, y down, as the mask and the screen have it.
struct RasterPoint {
    std::int32_t x = 0;
    std::int32_t y = 0;

    bool operator==(const RasterPoint&) const = default;
};

struct RasterLine {
    RasterPoint from;
    RasterPoint to;
};

enum class RasterError {
    // A point scaled past maxRasterCoordinate, or not a number: the size asked for is too large.
    PointOutOfRange,
    // The glyph's box is wider or taller than maxMaskSide.
    GlyphTooLarge,
};

} // namespace text
