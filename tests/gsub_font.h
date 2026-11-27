#pragma once

#include "font_builder.h"
#include "opened_font.h"

#include "text/glyph_digest.h"
#include "text/shaper.h"
#include "text/substitution_lookup.h"

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Fonts written by hand for GSUB's tests, and our shaping of them compared with HarfBuzz's.
namespace test {

// GSUB's lookup types (https://learn.microsoft.com/en-us/typography/opentype/spec/gsub#table-organization).
namespace gsubType {
constexpr std::uint16_t single = 1;
constexpr std::uint16_t multiple = 2;
constexpr std::uint16_t ligature = 4;
constexpr std::uint16_t context = 5;
constexpr std::uint16_t chainedContext = 6;
constexpr std::uint16_t extension = 7;
} // namespace gsubType

// Glyph i + 1 for characters[i], then extraGlyphs no character maps; each glyph's advance 100 plus its number, the em
// 1000 units. GSUB's latn script has one feature listing every lookup in order, or the featureLookups given.
struct GsubFontFields {
    std::vector<char32_t> characters = {};
    std::uint16_t extraGlyphs = 0;
    std::vector<LayoutLookup> lookups = {};
    std::string feature = "ccmp";
    std::optional<std::vector<std::uint16_t>> featureLookups = std::nullopt;
    std::optional<FontTable> gdef = std::nullopt;
    std::optional<FontTable> kern = std::nullopt;
};

OpenedFont gsubFont(const GsubFontFields& fields);

// Where our shaping first differs from HarfBuzz's, both with Latin's substitutions, "" when it does not. Offsets are
// left out: these fonts have no GPOS, so HarfBuzz places marks by its fallback (roadmap: mark attachment,
// `latin-shaping-2`).
std::string differenceWithoutOffsets(text::Shaper& shaper, const OpenedFont& font, std::u16string_view run);

// The font's GSUB lookup at the index, read; it views the font's bytes.
text::SubstitutionLookup lookupOf(const OpenedFont& font, std::uint16_t index);

// A digest of these glyphs, as a run of them makes.
text::GlyphDigest digestOf(std::initializer_list<std::uint16_t> glyphs);

std::vector<std::uint16_t> glyphsOf(const std::vector<text::ShapedGlyph>& glyphs);
std::vector<std::uint32_t> clustersOf(const std::vector<text::ShapedGlyph>& glyphs);

} // namespace test
