#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace test {

// One glyph as HarfBuzz shaped it, in font units: its cluster is the UTF-16 index of the character it came from.
struct HarfBuzzGlyph {
    std::uint16_t glyph = 0;
    std::uint32_t cluster = 0;
    std::int32_t xAdvance = 0;
    std::int32_t xOffset = 0;
    std::int32_t yOffset = 0;

    bool operator==(const HarfBuzzGlyph&) const = default;
};

// Every feature HarfBuzz's default shaper turns on for horizontal Latin (hb-ot-shape.cc), off but kern: for the tests
// of kerning alone. Normalization and hiding default-ignorables have no feature, so the tests keep to text they leave
// alone.
inline constexpr std::string_view kerningOnly =
    "-abvm,-blwm,-ccmp,-locl,-mark,-mkmk,-rlig,-calt,-clig,-curs,-dist,-liga,-rclt,-rvrn,-ltra,-ltrm";

// kerningOnly with the substitutions Latin shaping piece 3 runs turned back on (text::latinSubstitutionFeatures), what
// the tests compare by default; HarfBuzz's automatic fractions off: frac, numr and dnom are planned for every run but
// run only around U+2044 FRACTION SLASH, which CSS does not ask for.
inline constexpr std::string_view latinSubstitutions =
    "-abvm,-blwm,-mark,-mkmk,-calt,-curs,-dist,-rclt,-frac,-numr,-dnom";

// The lookups of GSUB or GPOS (tableTag "GSUB" or "GPOS") HarfBuzz would run for a left-to-right Latin run in the
// language (a BCP 47 tag) with these features (as shapeWithHarfBuzz's), sorted: its shape plan's
// (hb_ot_shape_plan_collect_lookups).
std::vector<std::uint16_t> lookupsWithHarfBuzz(std::span<const std::uint8_t> fontBytes, std::uint32_t faceIndex,
                                               std::string_view tableTag, std::string_view features,
                                               std::string_view language = "en");

// HarfBuzz's shaping of a left-to-right Latin run in one face of a font file, the tests' oracle
// (docs/research/SHAPING.md). features is a comma-separated list as hb-shape's --features ("" for its defaults).
std::vector<HarfBuzzGlyph> shapeWithHarfBuzz(std::span<const std::uint8_t> fontBytes, std::uint32_t faceIndex,
                                             std::u16string_view text, std::string_view features = latinSubstitutions);

std::string describe(const HarfBuzzGlyph& glyph);

} // namespace test
