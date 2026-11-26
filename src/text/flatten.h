#pragma once

#include "text/glyph_outline.h"
#include "text/raster_line.h"

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

namespace text {

// Where a glyph is drawn: font units scaled to pixels (ppem / unitsPerEm), then moved right by x subpixels, the
// glyph's subpixel phase.
struct GlyphPlacement {
    double pixelsPerUnit = 0;
    std::int32_t x = 0;
};

// The segments as straight lines in subpixels, into lines, cleared first; left empty on an error. Each contour ends
// where it started, closed when its segments do not close it. Lines of no length are left out.
std::expected<void, RasterError> flatten(std::span<const PathSegment> segments, GlyphPlacement placement,
                                         std::vector<RasterLine>& lines);

} // namespace text
