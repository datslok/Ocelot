#pragma once

#include "base/byte_view.h"
#include "text/font_error.h"

#include <cstdint>
#include <expected>
#include <optional>

// The small fixed tables a font is opened with: the fields later steps read, named as the spec names them.
namespace text {

// https://learn.microsoft.com/en-us/typography/opentype/spec/head
struct Head {
    std::uint16_t unitsPerEm = 0;
    // The box around every glyph.
    std::int16_t xMin = 0;
    std::int16_t yMin = 0;
    std::int16_t xMax = 0;
    std::int16_t yMax = 0;
    std::uint16_t macStyle = 0;
    std::uint16_t lowestRecPPEM = 0;
    // 0: loca holds 16-bit offsets, halved; 1: 32-bit offsets.
    std::int16_t indexToLocFormat = 0;
};

// https://learn.microsoft.com/en-us/typography/opentype/spec/hhea
struct Hhea {
    std::int16_t ascender = 0;
    std::int16_t descender = 0;
    std::int16_t lineGap = 0;
    std::uint16_t advanceWidthMax = 0;
    // How many glyphs hmtx gives an advance of their own; the rest share the last.
    std::uint16_t numberOfHMetrics = 0;
};

// https://learn.microsoft.com/en-us/typography/opentype/spec/maxp
struct Maxp {
    // 0x00005000 for CFF outlines, 0x00010000 for TrueType.
    std::uint32_t version = 0;
    std::uint16_t numGlyphs = 0;
    // Version 1.0 only, zero in 0.5. The font's own claims: limits are checked against the glyphs themselves.
    std::uint16_t maxPoints = 0;
    std::uint16_t maxContours = 0;
    std::uint16_t maxCompositePoints = 0;
    std::uint16_t maxCompositeContours = 0;
    std::uint16_t maxComponentDepth = 0;
};

// https://learn.microsoft.com/en-us/typography/opentype/spec/os2
struct Os2 {
    std::uint16_t version = 0;
    std::uint16_t usWeightClass = 0;
    std::uint16_t usWidthClass = 0;
    // Bit 7, USE_TYPO_METRICS, asks for the sTypo fields as line spacing.
    std::uint16_t fsSelection = 0;
    std::int16_t sTypoAscender = 0;
    std::int16_t sTypoDescender = 0;
    std::int16_t sTypoLineGap = 0;
    std::uint16_t usWinAscent = 0;
    std::uint16_t usWinDescent = 0;
    // From version 2 on.
    std::optional<std::int16_t> sxHeight;
    std::optional<std::int16_t> sCapHeight;
};

std::expected<Head, FontError> readHead(base::ByteView table);
std::expected<Maxp, FontError> readMaxp(base::ByteView table);
// numGlyphs from maxp bounds numberOfHMetrics.
std::expected<Hhea, FontError> readHhea(base::ByteView table, std::uint16_t numGlyphs);
// Nothing when the table is too short to hold version 0's fields.
std::optional<Os2> readOs2(base::ByteView table);

} // namespace text
