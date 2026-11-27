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
    // A default-ignorable GSUB's matching never passes over (UPROPS_MASK_HIDDEN, _hb_glyph_info_is_hidden): Mongolian
    // free variation selectors, tags, and CGJ where it keeps marks apart (Shaper's unhideGraphemeJoiners).
    bool hidden = false;
    // A space the font lacks, drawn as its U+0020 and sized by its kind once substitution is done
    // (_hb_ot_shape_fallback_spaces).
    bool fallbackSpace = false;
    GlyphProperties properties = {};
};

// The glyph a substitution makes, as HarfBuzz's replace_glyph and output_glyph_for_component: the old one's cluster,
// character and kind of fallback space, as HarfBuzz copies its info; substituted, so no longer a default-ignorable to
// hide; its properties GDEF's when GDEF has glyph classes, else the old one's (_set_glyph_class). HarfBuzz's guesses
// without GDEF for a ligature, and for a multiple substitution of one, come with roadmap piece 3c4.
inline ShapingGlyph substituted(const ShapingGlyph& old, std::uint16_t glyph, const GlyphDefinitions& definitions) {
    ShapingGlyph made = old;
    made.glyph = glyph;
    made.defaultIgnorable = false;
    if (definitions.hasGlyphClasses) {
        made.properties = definitions.propertiesOf(glyph);
    }
    return made;
}

} // namespace text
