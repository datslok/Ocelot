#pragma once

#include "harfbuzz_shaper.h"

#include "text/shaper.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace test {

std::vector<text::ShapedGlyph> shaped(text::Shaper& shaper, std::span<const char16_t> run);

// Whether a comparison with HarfBuzz reads glyphs' offsets. A font without GPOS has its marks placed by HarfBuzz's
// fallback (roadmap: mark attachment, `latin-shaping-2`), so until then its offsets are left out.
enum class Offsets {
    Compared,
    Skipped,
};

// Where our glyphs first differ from HarfBuzz's shaping with these features (shapeWithHarfBuzz's), or "" when every
// one matches.
std::string differenceFromHarfBuzz(text::Shaper& shaper, std::span<const std::uint8_t> fontBytes,
                                   std::uint32_t faceIndex, std::u16string_view run,
                                   Offsets offsets = Offsets::Compared, std::string_view features = latinSubstitutions);

} // namespace test
