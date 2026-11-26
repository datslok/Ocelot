#pragma once

#include "text/raster_line.h"
#include "text/rasterizer.h"

#include <span>

namespace test {

// The coverage text::Rasterizer should give, found another way for its tests to compare: each contour clipped
// against each pixel's square (Sutherland and Hodgman), the signed areas added, by the non-zero rule their size.
// Slow, in double; the same box as the rasterizer's. Lines chain into contours where one starts at the last's end.
text::GlyphMask exactCoverage(std::span<const text::RasterLine> lines);

} // namespace test
