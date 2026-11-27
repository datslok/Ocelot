#pragma once

#include "base/direct_mapped_cache.h"
#include "text/character_map.h"

#include <cstdint>

namespace text {

// A character's glyph through HarfBuzz's cmap cache (hb-ot-cmap-table.hh, accelerator_t::_cached_get, 256 slots,
// 1 KB), so a character read again costs no cmap search. Only found glyphs are kept, as in HarfBuzz: a character the
// font lacks is searched for each time. One a shaper; the map given must be the same each time.
class CharacterMapCache {
public:
    std::uint16_t glyphFor(const CharacterMap& map, char32_t codePoint) {
        if (std::uint32_t kept = 0; glyphs.get(codePoint, kept)) {
            return static_cast<std::uint16_t>(kept);
        }
        const std::uint16_t glyph = map.glyphFor(codePoint);
        if (glyph != 0) {
            glyphs.set(codePoint, glyph);
        }
        return glyph;
    }

private:
    // Code points of 21 bits (up to U+10FFFF; a wider one is never kept), glyph ids of 16.
    base::DirectMappedCache<21, 16> glyphs;
};

} // namespace text
