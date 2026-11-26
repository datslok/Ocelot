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

// Every feature HarfBuzz's default shaper turns on for horizontal Latin (hb-ot-shape.cc), off but kern: what
// text::shapeRun does so far. Normalization and hiding default-ignorables have no feature, so the tests keep to text
// they leave alone.
inline constexpr std::string_view kerningOnly =
    "-abvm,-blwm,-ccmp,-locl,-mark,-mkmk,-rlig,-calt,-clig,-curs,-dist,-liga,-rclt,-rvrn,-ltra,-ltrm";

// HarfBuzz's shaping of a left-to-right Latin run in one face of a font file, the tests' oracle
// (docs/research/SHAPING.md). features is a comma-separated list as hb-shape's --features ("" for its defaults).
std::vector<HarfBuzzGlyph> shapeWithHarfBuzz(std::span<const std::uint8_t> fontBytes, std::uint32_t faceIndex,
                                             std::u16string_view text, std::string_view features = kerningOnly);

std::string describe(const HarfBuzzGlyph& glyph);

} // namespace test
