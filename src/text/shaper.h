#pragma once

#include "text/character_map.h"
#include "text/character_map_cache.h"
#include "text/font.h"
#include "text/font_error.h"
#include "text/glyph_data.h"
#include "text/glyph_properties_cache.h"
#include "text/kerning.h"
#include "text/lookup_plan.h"
#include "text/pair_lookup.h"
#include "text/shaping_glyph.h"
#include "text/substitution.h"

#include <cstdint>
#include <expected>
#include <initializer_list>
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
 * cmap, or HarfBuzz's fallback for a space or U+2011 the font lacks; GSUB's single, multiple and ligature
 * substitutions; each glyph's advance from hmtx, then the run kerned and marks' advances zeroed, default-ignorables
 * hidden. No contextual substitutions or mark placement yet (the roadmap's Latin shaping pieces). Read once per font
 * and script; views the font file's bytes, which must outlive it. Not shared between threads: it keeps its working
 * space between runs, so shaping allocates nothing once that has grown.
 */
class Shaper {
public:
    // Refused when the font has no cmap or glyph data we read (a CFF font, for now). The language is an OpenType
    // language system tag, 0 for none (LayoutTable::languageSystem); the substitutions are the GSUB features run, as
    // latinSubstitutionFeatures, none for kerning alone.
    static std::expected<Shaper, FontError> read(const Font& font, std::uint32_t scriptTag, std::uint32_t languageTag,
                                                 std::span<const PlannedFeature> substitutions);

    // The run's glyphs into out, cleared first: one a code point, a surrogate alone read as U+FFFD, as HarfBuzz
    // replaces it; a default-ignorable left out only when the font has no space glyph to show it as. A run past 2^32
    // code units is the caller's bug and throws std::length_error.
    void shape(std::span<const char16_t> run, std::vector<ShapedGlyph>& out);

private:
    Shaper(CharacterMap map, GlyphData glyphs, Substitution substitution, Kerning kerning, std::uint16_t unitsPerEm);

    ShapingGlyph glyphFor(char32_t codePoint, std::uint32_t cluster);
    void position(std::vector<ShapedGlyph>& out) const;
    std::int32_t advanceOf(std::uint16_t glyph) const;
    std::int32_t fallbackSpaceAdvance(char32_t space) const;
    std::int32_t firstAdvanceOf(std::initializer_list<char32_t> characters, std::int32_t fallback) const;
    void zeroMarks(std::vector<ShapedGlyph>& out) const;
    void hideDefaultIgnorables(std::vector<ShapedGlyph>& out) const;

    CharacterMap map;
    CharacterMapCache glyphCache;
    GlyphData glyphs;
    Substitution substitution;
    Kerning kerning;
    GlyphPropertiesCache properties;
    std::uint16_t unitsPerEm;
    // The font's U+0020 glyph, 0 when it has none: what fallback spaces and default-ignorables are drawn as.
    std::uint16_t spaceGlyph;
    // The run's glyphs as shaping carries them, in logical order: out's glyph for glyph once positioned.
    std::vector<ShapingGlyph> runGlyphs;
    // What a substitution pass writes, then swapped with runGlyphs (Substitution::apply).
    std::vector<ShapingGlyph> spareGlyphs;
    std::vector<ValueRecord> adjustments;
};

} // namespace text
