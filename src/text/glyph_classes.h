#pragma once

#include "text/class_def.h"
#include "text/font.h"
#include "text/font_error.h"

#include <cstdint>
#include <expected>

namespace text {

// GDEF's glyph classes (https://learn.microsoft.com/en-us/typography/opentype/spec/gdef#glyph-class-definition-table),
// the ones lookup flags skip by.
enum class GlyphClass : std::uint16_t {
    Unlisted = 0,
    Base = 1,
    Ligature = 2,
    Mark = 3,
    Component = 4,
};

// GDEF's glyph class definition; one listing no glyph when the font has no GDEF or GDEF has no such table. Read when
// shaping first needs it, as the cmap is. Views the font file's bytes, which must outlive it.
std::expected<ClassDef, FontError> readGlyphClasses(const Font& font);

} // namespace text
