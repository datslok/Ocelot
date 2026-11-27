#pragma once

#include "text/glyph_definitions.h"

#include <cstdint>

namespace text {

// A glyph as shaping carries it from the cmap through substitution and kerning, as HarfBuzz's hb_glyph_info_t: its
// cluster, the UTF-16 index of where its grapheme cluster starts; the character it came from; and the properties
// lookups skip it by, GDEF's or its character's (GlyphDefinitions::hasGlyphClasses).
struct ShapingGlyph {
    std::uint16_t glyph = 0;
    std::uint32_t cluster = 0;
    char32_t codePoint = 0;
    // A default-ignorable character no substitution has touched (_hb_glyph_info_is_default_ignorable): no pair takes
    // it as its second glyph, as HarfBuzz's matcher skips it (may_skip in hb-ot-layout-gsubgpos.hh), so A, U+200B, V
    // kerns as AV; and it is hidden after kerning.
    bool defaultIgnorable = false;
    // A space the font lacks, drawn as its U+0020 and sized by its kind once substitution is done
    // (_hb_ot_shape_fallback_spaces).
    bool fallbackSpace = false;
    GlyphProperties properties = {};
};

} // namespace text
