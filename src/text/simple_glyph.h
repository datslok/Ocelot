#pragma once

#include "base/byte_view.h"
#include "text/font_error.h"
#include "text/glyph_outline.h"

#include <cstddef>
#include <cstdint>
#include <expected>

namespace text {

// A simple glyph's points and contours (glyf, "Simple Glyph Description"), appended to out; bytes is the whole glyph,
// its 10-byte header included. Refused as BadGlyph when its bytes break a rule, GlyphTooComplex when out would hold
// more than maxPoints. Used by GlyphData, which flattens composites into the same outline.
std::expected<void, FontError> appendSimpleGlyph(base::ByteView bytes, std::uint16_t numberOfContours,
                                                 std::size_t maxPoints, GlyphOutline& out);

} // namespace text
