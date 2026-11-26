#pragma once

#include "base/byte_view.h"
#include "text/font_error.h"

#include <cstdint>
#include <expected>

namespace text {

// A Class Definition table of GPOS, GSUB or GDEF (https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2
// #class-definition-table): a class for each glyph, 0 for any it does not list. Format 1 is an array from a start
// glyph, format 2 ranges; checked whole when read. Views the font file's bytes, which must outlive it. One made by
// default lists no glyph: a font without GDEF's classes reads as one.
class ClassDef {
public:
    ClassDef() = default;

    // The table starting at the subtable's offset to it; its length is read from it.
    static std::expected<ClassDef, FontError> read(base::ByteView fromOffset);

    std::uint16_t classOf(std::uint16_t glyph) const;

private:
    ClassDef(base::ByteView table, std::uint16_t format, std::uint16_t firstGlyph, std::uint16_t entryCount);

    std::uint16_t format1Class(std::uint16_t glyph) const;
    std::uint16_t format2Class(std::uint16_t glyph) const;

    base::ByteView table;
    std::uint16_t format = 0;
    // Format 1's startGlyphID; unused by format 2.
    std::uint16_t firstGlyph = 0;
    // Format 1's glyphs or format 2's ranges.
    std::uint16_t entryCount = 0;
};

} // namespace text
