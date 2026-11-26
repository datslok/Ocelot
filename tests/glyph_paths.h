#pragma once

#include "text/glyph_outline.h"

#include <string>

// Outlines written as the font dumps write paths (tools/dump_font.py): "M 0 0 L 10 0 Q 5 5 10 10 Z", whole numbers
// without a decimal point, others in their shortest exact form.
namespace test {

std::string pathText(const text::GlyphOutline& outline);

} // namespace test
