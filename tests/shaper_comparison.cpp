#include "shaper_comparison.h"

#include "harfbuzz_shaper.h"

#include <format>

namespace test {

std::vector<text::ShapedGlyph> shaped(text::Shaper& shaper, std::span<const char16_t> run) {
    std::vector<text::ShapedGlyph> glyphs;
    shaper.shape(run, glyphs);
    return glyphs;
}

std::string differenceFromHarfBuzz(text::Shaper& shaper, std::span<const std::uint8_t> fontBytes,
                                   std::uint32_t faceIndex, std::u16string_view run, Offsets offsets,
                                   std::string_view features) {
    const auto ours = shaped(shaper, run);
    auto theirs = shapeWithHarfBuzz(fontBytes, faceIndex, run, features);
    for (std::size_t index = 0; index < ours.size() && index < theirs.size(); ++index) {
        const bool withOffsets = offsets == Offsets::Compared;
        const HarfBuzzGlyph mine = {
            .glyph = ours[index].glyph,
            .cluster = ours[index].cluster,
            .xAdvance = ours[index].xAdvance,
            .xOffset = withOffsets ? ours[index].xOffset : 0,
            .yOffset = withOffsets ? ours[index].yOffset : 0,
        };
        if (!withOffsets) {
            theirs[index].xOffset = 0;
            theirs[index].yOffset = 0;
        }
        if (mine != theirs[index]) {
            return std::format("glyph {}: ours {}, HarfBuzz {}", index, describe(mine), describe(theirs[index]));
        }
    }
    if (ours.size() != theirs.size()) {
        return std::format("{} glyphs, HarfBuzz {}", ours.size(), theirs.size());
    }
    return "";
}

} // namespace test
