#pragma once

#include "font_dump.h"

#include "base/byte_view.h"
#include "text/character_map.h"
#include "text/font.h"
#include "text/glyph_data.h"

#include <cstdint>
#include <vector>

namespace test {

// A test font opened for drawing: its bytes, which the rest views, its glyphs and characters.
struct OpenedFont {
    explicit OpenedFont(const TestFont& testFont)
        : bytes(readFontBytes(testFont)), font(*text::openFont(base::ByteView(bytes))),
          glyphs(*text::GlyphData::read(font)), map(*text::readCharacterMap(font)) {}

    std::uint16_t glyph(char32_t character) const {
        return map.glyphFor(character);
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
