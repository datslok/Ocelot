#pragma once

#include "text/character_map.h"
#include "text/font.h"
#include "text/font_error.h"
#include "text/glyph_data.h"
#include "text/kerning.h"
#include "text/pair_lookup.h"

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

namespace text {

// One glyph of a shaped run, in font units. Its cluster is the UTF-16 index of the character it came from, as
// HarfBuzz's, so a caller maps glyphs back to text.
struct ShapedGlyph {
    std::uint16_t glyph = 0;
    std::uint32_t cluster = 0;
    std::int32_t xAdvance = 0;
    std::int32_t xOffset = 0;
    std::int32_t yOffset = 0;

    bool operator==(const ShapedGlyph&) const = default;
};

/*
 * Left-to-right runs of one font and script to glyphs (docs/architecture/shaping.md): each character to its glyph by
 * cmap, its advance from hmtx, then the run kerned. No substitutions or mark placement yet (the roadmap's Latin
 * shaping pieces). Read once per font and script; views the font file's bytes, which must outlive it. Not shared
 * between threads: it keeps its working space between runs, so shaping allocates nothing once that has grown.
 */
class Shaper {
public:
    // Refused when the font has no cmap or glyph data we read (a CFF font, for now).
    static std::expected<Shaper, FontError> read(const Font& font, std::uint32_t scriptTag);

    // The run's glyphs into out, cleared first: one a code point, a surrogate alone read as U+FFFD, as HarfBuzz
    // replaces it. A run past 2^32 code units is the caller's bug and throws std::length_error.
    void shape(std::span<const char16_t> run, std::vector<ShapedGlyph>& out);

private:
    Shaper(CharacterMap map, GlyphData glyphs, Kerning kerning);

    CharacterMap map;
    GlyphData glyphs;
    Kerning kerning;
    std::vector<std::uint16_t> glyphIds;
    std::vector<ValueRecord> adjustments;
};

} // namespace text
