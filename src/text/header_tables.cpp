#include "text/header_tables.h"

namespace text {

namespace {

constexpr std::uint64_t headSize = 54;
constexpr std::uint32_t headMagicNumber = 0x5F0F3CF5;
// "Valid range is from 16 to 16384."
constexpr std::uint16_t minUnitsPerEm = 16;
constexpr std::uint16_t maxUnitsPerEm = 16384;

constexpr std::uint64_t hheaSize = 36;

constexpr std::uint32_t maxpVersionHalf = 0x00005000;
constexpr std::uint32_t maxpVersionOne = 0x00010000;
constexpr std::uint64_t maxpVersionHalfSize = 6;
constexpr std::uint64_t maxpVersionOneSize = 32;

// Version 0 ends after usWinDescent; version 2's fields end after usMaxContext.
constexpr std::uint64_t os2VersionZeroSize = 78;
constexpr std::uint64_t os2VersionTwoSize = 96;

} // namespace

std::expected<Head, FontError> readHead(base::ByteView table) {
    const auto fields = table.slice(0, headSize);
    if (!fields || fields->u32(12) != headMagicNumber) {
        return std::unexpected(FontError::BadHead);
    }
    const Head head{
        .unitsPerEm = fields->u16(18),
        .xMin = fields->i16(36),
        .yMin = fields->i16(38),
        .xMax = fields->i16(40),
        .yMax = fields->i16(42),
        .macStyle = fields->u16(44),
        .lowestRecPPEM = fields->u16(46),
        .indexToLocFormat = fields->i16(50),
    };
    if (head.unitsPerEm < minUnitsPerEm || head.unitsPerEm > maxUnitsPerEm) {
        return std::unexpected(FontError::BadHead);
    }
    if (head.indexToLocFormat != 0 && head.indexToLocFormat != 1) {
        return std::unexpected(FontError::BadHead);
    }
    return head;
}

std::expected<Maxp, FontError> readMaxp(base::ByteView table) {
    if (table.size() < 4) {
        return std::unexpected(FontError::BadMaxp);
    }
    const std::uint32_t version = table.u32(0);
    const std::uint64_t size = version == maxpVersionOne ? maxpVersionOneSize : maxpVersionHalfSize;
    const auto fields = table.slice(0, size);
    if ((version != maxpVersionHalf && version != maxpVersionOne) || !fields) {
        return std::unexpected(FontError::BadMaxp);
    }
    Maxp maxp{.version = version, .numGlyphs = fields->u16(4)};
    // Glyph 0 is .notdef, which every font must have ("The first glyph (glyph index 0) must be the .notdef glyph").
    if (maxp.numGlyphs == 0) {
        return std::unexpected(FontError::BadMaxp);
    }
    if (version == maxpVersionOne) {
        maxp.maxPoints = fields->u16(6);
        maxp.maxContours = fields->u16(8);
        maxp.maxCompositePoints = fields->u16(10);
        maxp.maxCompositeContours = fields->u16(12);
        maxp.maxComponentDepth = fields->u16(30);
    }
    return maxp;
}

std::expected<Hhea, FontError> readHhea(base::ByteView table, std::uint16_t numGlyphs) {
    const auto fields = table.slice(0, hheaSize);
    if (!fields) {
        return std::unexpected(FontError::BadHhea);
    }
    const Hhea hhea{
        .ascender = fields->i16(4),
        .descender = fields->i16(6),
        .lineGap = fields->i16(8),
        .advanceWidthMax = fields->u16(10),
        .numberOfHMetrics = fields->u16(34),
    };
    // hmtx holds numberOfHMetrics advances and every glyph needs one: at least 1, at most one a glyph.
    if (hhea.numberOfHMetrics == 0 || hhea.numberOfHMetrics > numGlyphs) {
        return std::unexpected(FontError::BadHhea);
    }
    return hhea;
}

// A table shorter than version 0's is read as none rather than refusing the font: old Apple fonts have a 68-byte
// one, and hhea holds the line metrics too. The version 2 fields need both the version and their bytes.
std::optional<Os2> readOs2(base::ByteView table) {
    const auto fields = table.slice(0, os2VersionZeroSize);
    if (!fields) {
        return std::nullopt;
    }
    Os2 os2{
        .version = fields->u16(0),
        .usWeightClass = fields->u16(4),
        .usWidthClass = fields->u16(6),
        .fsSelection = fields->u16(62),
        .sTypoAscender = fields->i16(68),
        .sTypoDescender = fields->i16(70),
        .sTypoLineGap = fields->i16(72),
        .usWinAscent = fields->u16(74),
        .usWinDescent = fields->u16(76),
        .sxHeight = std::nullopt,
        .sCapHeight = std::nullopt,
    };
    const auto versionTwoFields = table.slice(0, os2VersionTwoSize);
    if (os2.version >= 2 && versionTwoFields) {
        os2.sxHeight = versionTwoFields->i16(86);
        os2.sCapHeight = versionTwoFields->i16(88);
    }
    return os2;
}

} // namespace text
