#pragma once

#include "base/byte_view.h"
#include "text/font.h"
#include "text/font_error.h"

#include <cstdint>
#include <expected>

namespace text {

// One cmap subtable, characters to glyphs (https://learn.microsoft.com/en-us/typography/opentype/spec/cmap):
// format 4 (segments, the 16-bit form) or 12 (groups, the 32-bit form), checked whole when read, so a lookup is a
// binary search that cannot go wrong. Views the font file's bytes, which must outlive it.
class CharacterMap {
public:
    // The subtable starting at the record's offset (its length read from it), checked against its format's rules.
    static std::expected<CharacterMap, FontError> read(base::ByteView fromOffset, std::uint16_t platformID,
                                                       std::uint16_t encodingID, std::uint16_t numGlyphs);

    // The glyph for the character; 0, .notdef, when the font has none or names a glyph past numGlyphs. In the symbol
    // encoding (3, 0), a character up to U+00FF without one is looked up again at U+F000 above it, as Windows does.
    std::uint16_t glyphFor(char32_t codePoint) const;

    std::uint16_t platformID() const {
        return platform;
    }
    std::uint16_t encodingID() const {
        return encoding;
    }
    std::uint16_t format() const {
        return subtableFormat;
    }

private:
    CharacterMap(base::ByteView subtable, std::uint16_t platformID, std::uint16_t encodingID, std::uint16_t format,
                 std::uint32_t entryCount, std::uint16_t numGlyphs);

    // The subtable's own glyph for the character, nothing more.
    std::uint16_t lookUp(char32_t codePoint) const;
    std::uint16_t format4Glyph(char32_t codePoint) const;
    std::uint16_t format12Glyph(char32_t codePoint) const;
    // The glyph, or 0 when it is past the font's glyphs: later tables are read by glyph number.
    std::uint16_t inFont(std::uint64_t glyph) const;

    base::ByteView subtable;
    std::uint16_t platform = 0;
    std::uint16_t encoding = 0;
    std::uint16_t subtableFormat = 0;
    // Format 4's segments or format 12's groups.
    std::uint32_t entryCount = 0;
    std::uint16_t numGlyphs = 0;
};

// The subtable the spec prefers among those of formats we read: 32-bit Unicode first, then 16-bit, the symbol
// encoding last.
std::expected<CharacterMap, FontError> readCharacterMap(const Font& font);

// The subtable of this platform and encoding, whether or not it is the preferred one: tests check each.
std::expected<CharacterMap, FontError> readCmapSubtable(const Font& font, std::uint16_t platformID,
                                                        std::uint16_t encodingID);

} // namespace text
