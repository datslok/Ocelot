#pragma once

#include "base/direct_mapped_cache.h"
#include "text/glyph_definitions.h"

#include <cstdint>

namespace text {

// A glyph's properties as shaping reads them, GDEF's through HarfBuzz's glyph_props_cache (GDEF.hh, 256 slots, 512
// bytes), so a glyph read again costs no ClassDef search. Marks are never kept, as in HarfBuzz, whose mark properties
// overflow the slot's 3 bits: their attachment class would not fit. One a shaper; the definitions given must be the
// same each time.
class GlyphPropertiesCache {
public:
    // GDEF's classes when it has them, else the character's, as HarfBuzz (hb_ot_substitute_plan).
    GlyphProperties propertiesOf(const GlyphDefinitions& definitions, std::uint16_t glyph, char32_t codePoint,
                                 bool defaultIgnorable) {
        if (!definitions.hasGlyphClasses) {
            return synthesizedProperties(codePoint, defaultIgnorable);
        }
        if (std::uint32_t glyphClass = 0; classes.get(glyph, glyphClass)) {
            return {.glyphClass = static_cast<GlyphClass>(glyphClass)};
        }
        const GlyphProperties properties = definitions.propertiesOf(glyph);
        if (properties.glyphClass != GlyphClass::Mark) {
            classes.set(glyph, static_cast<std::uint32_t>(properties.glyphClass));
        }
        return properties;
    }

private:
    // Glyph ids of 16 bits, classes of 3 (0 to 4; a ClassDef's wider value is not kept).
    base::DirectMappedCache<16, 3> classes;
};

} // namespace text
