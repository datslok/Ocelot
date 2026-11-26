#include "text/character_map.h"

#include <vector>

namespace text {

namespace {

constexpr std::uint64_t cmapHeaderSize = 4;
constexpr std::uint64_t encodingRecordSize = 8;
// format, length, language, segCountX2, searchRange, entrySelector, rangeShift.
constexpr std::uint64_t format4HeaderSize = 14;
// format, reserved, length, language, numGroups.
constexpr std::uint64_t format12HeaderSize = 16;
constexpr std::uint64_t format12GroupSize = 12;
constexpr char32_t lastCodePoint = 0x10FFFF;
// Where symbol fonts keep the codes U+0000 to U+00FF.
constexpr char32_t symbolArea = 0xF000;

struct Encoding {
    std::uint16_t platformID = 0;
    std::uint16_t encodingID = 0;
};

// The cmap section's guidance, in order: "If a font has both 16-bit and 32-bit Unicode subtables, the 32-bit
// encoding should be used": Windows' full repertoire (3, 10), the Unicode platform's (0, 6) and (0, 4); then the BMP,
// Windows' (3, 1) and the Unicode platform's (0, 3), then its deprecated encodings. The symbol encoding (3, 0) last
// (glyphFor also looks its codes up in the private use area).
constexpr Encoding preferredEncodings[] = {
    {3, 10}, {0, 6}, {0, 4}, {3, 1}, {0, 3}, {0, 2}, {0, 1}, {0, 0}, {3, 0},
};

// Where format 4's arrays start, each segCount 16-bit numbers after the header: endCode, a reserved pad, startCode,
// idDelta, idRangeOffset; glyphIdArray after them.
struct Format4Arrays {
    std::uint64_t endCodes = 0;
    std::uint64_t startCodes = 0;
    std::uint64_t idDeltas = 0;
    std::uint64_t idRangeOffsets = 0;
    std::uint64_t end = 0;
};

Format4Arrays format4Arrays(std::uint64_t segCount) {
    return {
        .endCodes = format4HeaderSize,
        .startCodes = format4HeaderSize + 2 * segCount + 2,
        .idDeltas = format4HeaderSize + 4 * segCount + 2,
        .idRangeOffsets = format4HeaderSize + 6 * segCount + 2,
        .end = format4HeaderSize + 8 * segCount + 2,
    };
}

struct EncodingRecord {
    std::uint16_t platformID = 0;
    std::uint16_t encodingID = 0;
    std::uint32_t subtableOffset = 0;
};

// The cmap's records (#cmap-header), each checked to start inside the table with room for its format number.
std::expected<std::vector<EncodingRecord>, FontError> readEncodingRecords(base::ByteView table) {
    const auto header = table.slice(0, cmapHeaderSize);
    if (!header) {
        return std::unexpected(FontError::BadCmap);
    }
    const std::uint16_t numTables = header->u16(2);
    const auto records = table.slice(cmapHeaderSize, encodingRecordSize * numTables);
    if (!records) {
        return std::unexpected(FontError::BadCmap);
    }
    std::vector<EncodingRecord> encodingRecords;
    encodingRecords.reserve(numTables);
    for (std::size_t index = 0; index < numTables; ++index) {
        const std::size_t at = index * encodingRecordSize;
        const EncodingRecord record{
            .platformID = records->u16(at),
            .encodingID = records->u16(at + 2),
            .subtableOffset = records->u32(at + 4),
        };
        if (!table.slice(record.subtableOffset, 2)) {
            return std::unexpected(FontError::BadCmap);
        }
        encodingRecords.push_back(record);
    }
    return encodingRecords;
}

std::expected<base::ByteView, FontError> cmapOf(const Font& font) {
    const auto table = font.directory.find(tagOf("cmap"));
    if (!table) {
        return std::unexpected(FontError::MissingTable);
    }
    return *table;
}

// Format 4's rules (#format-4-segment-mapping-to-delta-values), checked once so glyphFor's search needs none: an
// even, non-zero segCountX2; the arrays inside the subtable; each segment's start at most its end, the segments
// sorted and apart; the last ending at 0xFFFF, which ends the search ("the final start and end code values must be
// 0xFFFF"; only the end is needed, and checked); each idRangeOffset reaching only glyphs inside the subtable.
// Every format 4 subtable on Windows and in the test fonts keeps these (docs/research/FONTS.md).
std::expected<std::uint32_t, FontError> checkFormat4(base::ByteView subtable) {
    if (subtable.size() < format4HeaderSize) {
        return std::unexpected(FontError::BadCmap);
    }
    const std::uint16_t segCountX2 = subtable.u16(6);
    if (segCountX2 == 0 || segCountX2 % 2 != 0) {
        return std::unexpected(FontError::BadCmap);
    }
    const std::uint32_t segCount = segCountX2 / 2u;
    const Format4Arrays arrays = format4Arrays(segCount);
    if (!subtable.slice(0, arrays.end)) {
        return std::unexpected(FontError::BadCmap);
    }
    std::uint16_t previousEnd = 0;
    for (std::uint32_t index = 0; index < segCount; ++index) {
        const std::uint16_t startCode = subtable.u16(arrays.startCodes + 2 * index);
        const std::uint16_t endCode = subtable.u16(arrays.endCodes + 2 * index);
        if (startCode > endCode || (index > 0 && startCode <= previousEnd)) {
            return std::unexpected(FontError::BadCmap);
        }
        previousEnd = endCode;
        // The address glyphFor reads for endCode, the segment's farthest.
        const std::uint64_t rangeOffsetAt = arrays.idRangeOffsets + 2 * index;
        const std::uint16_t idRangeOffset = subtable.u16(rangeOffsetAt);
        if (idRangeOffset != 0 && !subtable.slice(rangeOffsetAt + idRangeOffset + 2 * (endCode - startCode), 2)) {
            return std::unexpected(FontError::BadCmap);
        }
    }
    if (previousEnd != 0xFFFF) {
        return std::unexpected(FontError::BadCmap);
    }
    return segCount;
}

// Format 12's rules (#format-12-segmented-coverage): the groups inside the subtable, each start at most its end and
// that end a code point, the groups "sorted by increasing startCharCode" and apart.
std::expected<std::uint32_t, FontError> checkFormat12(base::ByteView subtable) {
    if (subtable.size() < format12HeaderSize) {
        return std::unexpected(FontError::BadCmap);
    }
    const std::uint32_t numGroups = subtable.u32(12);
    if (!subtable.slice(format12HeaderSize, format12GroupSize * numGroups)) {
        return std::unexpected(FontError::BadCmap);
    }
    for (std::uint32_t index = 0; index < numGroups; ++index) {
        const std::uint64_t at = format12HeaderSize + format12GroupSize * index;
        const std::uint32_t startCharCode = subtable.u32(at);
        const std::uint32_t endCharCode = subtable.u32(at + 4);
        const bool afterPrevious = index == 0 || startCharCode > subtable.u32(at - format12GroupSize + 4);
        if (startCharCode > endCharCode || endCharCode > lastCodePoint || !afterPrevious) {
            return std::unexpected(FontError::BadCmap);
        }
    }
    return numGroups;
}

// The bytes the subtable's own length says it has: a u16 at 2 for format 4, a u32 at 4 for format 12.
std::optional<base::ByteView> sizedSubtable(base::ByteView fromOffset, std::uint16_t format) {
    if (format == 4) {
        return fromOffset.size() < 4 ? std::nullopt : fromOffset.slice(0, fromOffset.u16(2));
    }
    return fromOffset.size() < 8 ? std::nullopt : fromOffset.slice(0, fromOffset.u32(4));
}

} // namespace

CharacterMap::CharacterMap(base::ByteView subtable, std::uint16_t platformID, std::uint16_t encodingID,
                           std::uint16_t format, std::uint32_t entryCount, std::uint16_t numGlyphs)
    : subtable(subtable), platform(platformID), encoding(encodingID), subtableFormat(format), entryCount(entryCount),
      numGlyphs(numGlyphs) {}

std::expected<CharacterMap, FontError> CharacterMap::read(base::ByteView fromOffset, std::uint16_t platformID,
                                                          std::uint16_t encodingID, std::uint16_t numGlyphs) {
    if (fromOffset.size() < 2) {
        return std::unexpected(FontError::BadCmap);
    }
    const std::uint16_t format = fromOffset.u16(0);
    if (format != 4 && format != 12) {
        return std::unexpected(FontError::NoUsableCmap);
    }
    const auto subtable = sizedSubtable(fromOffset, format);
    if (!subtable) {
        return std::unexpected(FontError::BadCmap);
    }
    const auto entryCount = format == 4 ? checkFormat4(*subtable) : checkFormat12(*subtable);
    if (!entryCount) {
        return std::unexpected(entryCount.error());
    }
    return CharacterMap(*subtable, platformID, encodingID, format, *entryCount, numGlyphs);
}

std::uint16_t CharacterMap::glyphFor(char32_t codePoint) const {
    const std::uint16_t glyph = lookUp(codePoint);
    // Symbol fonts (Symbol, Wingdings) keep their glyphs at U+F000 to U+F0FF, which Windows also reaches from U+0000
    // to U+00FF (the spec's "Non-Standard (Symbol) Fonts"), as HarfBuzz does (_hb_symbol_pua_map). We differ from
    // HarfBuzz for fonts whose OS/2 names an Arabic code page: its own maps for those wait for a font that needs them.
    if (glyph == 0 && platform == 3 && encoding == 0 && codePoint <= 0xFF) {
        return lookUp(symbolArea + codePoint);
    }
    return glyph;
}

std::uint16_t CharacterMap::lookUp(char32_t codePoint) const {
    return subtableFormat == 4 ? format4Glyph(codePoint) : format12Glyph(codePoint);
}

std::uint16_t CharacterMap::inFont(std::uint64_t glyph) const {
    return glyph < numGlyphs ? static_cast<std::uint16_t>(glyph) : 0;
}

// The spec's search: "the first endCode that is greater than or equal to the character code to be mapped"; then
// idDelta added (modulo 65536), or with idRangeOffset, "glyphId = *(idRangeOffset[i]/2 + (c - startCode[i]) +
// &idRangeOffset[i])", idDelta added to it unless it is 0, "which indicates missingGlyph".
std::uint16_t CharacterMap::format4Glyph(char32_t codePoint) const {
    if (codePoint > 0xFFFF) {
        return 0;
    }
    const auto code = static_cast<std::uint16_t>(codePoint);
    const Format4Arrays arrays = format4Arrays(entryCount);
    std::uint32_t low = 0;
    std::uint32_t high = entryCount;
    while (low < high) {
        const std::uint32_t middle = low + (high - low) / 2;
        if (subtable.u16(arrays.endCodes + 2 * middle) < code) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    // The last endCode is 0xFFFF, checked when read, so low is a segment.
    const std::uint16_t startCode = subtable.u16(arrays.startCodes + 2 * low);
    if (code < startCode) {
        return 0;
    }
    const std::uint16_t idDelta = subtable.u16(arrays.idDeltas + 2 * low);
    const std::uint64_t rangeOffsetAt = arrays.idRangeOffsets + 2 * low;
    const std::uint16_t idRangeOffset = subtable.u16(rangeOffsetAt);
    if (idRangeOffset == 0) {
        return inFont(static_cast<std::uint16_t>(code + idDelta));
    }
    const std::uint16_t glyph = subtable.u16(rangeOffsetAt + idRangeOffset + 2 * (code - startCode));
    return glyph == 0 ? 0 : inFont(static_cast<std::uint16_t>(glyph + idDelta));
}

// The first group whose end is at least the code point; it maps the code point if its start is at most it.
std::uint16_t CharacterMap::format12Glyph(char32_t codePoint) const {
    if (codePoint > lastCodePoint) {
        return 0;
    }
    std::uint32_t low = 0;
    std::uint32_t high = entryCount;
    while (low < high) {
        const std::uint32_t middle = low + (high - low) / 2;
        if (subtable.u32(format12HeaderSize + format12GroupSize * middle + 4) < codePoint) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    if (low == entryCount) {
        return 0;
    }
    const std::uint64_t at = format12HeaderSize + format12GroupSize * low;
    const std::uint32_t startCharCode = subtable.u32(at);
    // Said, not left to the subtraction below wrapping past numGlyphs, which would give 0 too.
    if (codePoint < startCharCode) {
        return 0;
    }
    return inFont(std::uint64_t{subtable.u32(at + 8)} + (codePoint - startCharCode));
}

std::expected<CharacterMap, FontError> readCharacterMap(const Font& font) {
    const auto table = cmapOf(font);
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto records = readEncodingRecords(*table);
    if (!records) {
        return std::unexpected(records.error());
    }
    for (const Encoding& encoding : preferredEncodings) {
        for (const EncodingRecord& record : *records) {
            if (record.platformID != encoding.platformID || record.encodingID != encoding.encodingID) {
                continue;
            }
            // Room for the format was checked with the record.
            const base::ByteView fromOffset = *table->sliceFrom(record.subtableOffset);
            const std::uint16_t format = fromOffset.u16(0);
            if (format == 4 || format == 12) {
                return CharacterMap::read(fromOffset, record.platformID, record.encodingID, font.maxp.numGlyphs);
            }
        }
    }
    return std::unexpected(FontError::NoUsableCmap);
}

std::expected<CharacterMap, FontError> readCmapSubtable(const Font& font, std::uint16_t platformID,
                                                        std::uint16_t encodingID) {
    const auto table = cmapOf(font);
    if (!table) {
        return std::unexpected(table.error());
    }
    const auto records = readEncodingRecords(*table);
    if (!records) {
        return std::unexpected(records.error());
    }
    for (const EncodingRecord& record : *records) {
        if (record.platformID == platformID && record.encodingID == encodingID) {
            return CharacterMap::read(*table->sliceFrom(record.subtableOffset), platformID, encodingID,
                                      font.maxp.numGlyphs);
        }
    }
    return std::unexpected(FontError::NoUsableCmap);
}

} // namespace text
