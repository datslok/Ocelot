#pragma once

#include "font_dump.h"

#include "base/byte_view.h"
#include "text/character_map.h"
#include "text/font.h"
#include "text/glyph_data.h"
#include "text/lookup_plan.h"
#include "text/shaper.h"
#include "text/table_directory.h"

#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace test {

// A font opened for drawing: its bytes, which the rest views, its glyphs and characters. A font that does not open
// throws std::bad_expected_access, failing the test (value(), not *, which would read an error as a value).
struct OpenedFont {
    explicit OpenedFont(const TestFont& testFont) : OpenedFont(readFontBytes(testFont)) {}

    explicit OpenedFont(std::vector<std::uint8_t> fileBytes, std::uint32_t faceIndex = 0)
        : bytes(std::move(fileBytes)), font(text::openFont(base::ByteView(bytes), faceIndex).value()),
          glyphs(text::GlyphData::read(font).value()), map(text::readCharacterMap(font).value()) {}

    std::uint16_t glyph(char32_t character) const {
        return map.glyphFor(character);
    }

    // A shaper for English Latin text running these substitutions, Latin's by default as the oracle's
    // latinSubstitutions (none for kerning alone); viewing these bytes, so it must not outlive this font. ENG is the
    // language system HarfBuzz picks for the "en" the tests' oracle sets (tests/harfbuzz_shaper.h).
    text::Shaper
    latinShaper(std::span<const text::PlannedFeature> substitutions = text::latinSubstitutionFeatures) const {
        return text::Shaper::read(font, text::tagOf("latn"), text::tagOf("ENG "), substitutions).value();
    }

    std::uint16_t unitsPerEm() const {
        return font.head.unitsPerEm;
    }

    std::vector<std::uint8_t> bytes;
    text::Font font;
    text::GlyphData glyphs;
    text::CharacterMap map;
};

} // namespace test
