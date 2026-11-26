#include "text/class_def.h"

namespace text {

namespace {

// format, startGlyphID, glyphCount.
constexpr std::uint64_t format1HeaderSize = 6;
// format, classRangeCount.
constexpr std::uint64_t format2HeaderSize = 4;
// startGlyphID, endGlyphID, class.
constexpr std::uint64_t classRangeSize = 6;

// Format 2's ranges (#class-definition-table-format-2): "ordered by startGlyphID", each start at most its end, apart
// from the one before, so a glyph is in one range at most and the binary search finds it. All 738 such tables in
// Windows' kerning keep these (docs/research/FONTS.md).
bool format2RangesSorted(base::ByteView table, std::uint16_t rangeCount) {
    for (std::uint32_t index = 0; index < rangeCount; ++index) {
        const std::uint64_t at = format2HeaderSize + classRangeSize * index;
        const bool afterPrevious = index == 0 || table.u16(at) > table.u16(at - classRangeSize + 2);
        if (table.u16(at) > table.u16(at + 2) || !afterPrevious) {
            return false;
        }
    }
    return true;
}

} // namespace

ClassDef::ClassDef(base::ByteView table, std::uint16_t format, std::uint16_t firstGlyph, std::uint16_t entryCount)
    : table(table), format(format), firstGlyph(firstGlyph), entryCount(entryCount) {}

std::expected<ClassDef, FontError> ClassDef::read(base::ByteView fromOffset) {
    if (fromOffset.size() < 2) {
        return std::unexpected(FontError::BadClassDef);
    }
    const std::uint16_t format = fromOffset.u16(0);
    // Format 1 (#class-definition-table-format-1): its array inside the table, nothing more to check.
    if (format == 1) {
        const auto header = fromOffset.slice(0, format1HeaderSize);
        if (!header) {
            return std::unexpected(FontError::BadClassDef);
        }
        const std::uint16_t startGlyph = header->u16(2);
        const std::uint16_t glyphCount = header->u16(4);
        const auto table = fromOffset.slice(0, format1HeaderSize + 2 * std::uint64_t{glyphCount});
        if (!table) {
            return std::unexpected(FontError::BadClassDef);
        }
        return ClassDef(*table, format, startGlyph, glyphCount);
    }
    if (format == 2) {
        const auto header = fromOffset.slice(0, format2HeaderSize);
        if (!header) {
            return std::unexpected(FontError::BadClassDef);
        }
        const std::uint16_t rangeCount = header->u16(2);
        const auto table = fromOffset.slice(0, format2HeaderSize + classRangeSize * rangeCount);
        if (!table || !format2RangesSorted(*table, rangeCount)) {
            return std::unexpected(FontError::BadClassDef);
        }
        return ClassDef(*table, format, 0, rangeCount);
    }
    return std::unexpected(FontError::BadClassDef);
}

std::uint16_t ClassDef::classOf(std::uint16_t glyph) const {
    if (format == 1) {
        return format1Class(glyph);
    }
    if (format == 2) {
        return format2Class(glyph);
    }
    // Made by default: no glyph listed.
    return 0;
}

// "classValueArray[glyphCount]: Array of Class Values — one per glyph ID", from startGlyphID.
std::uint16_t ClassDef::format1Class(std::uint16_t glyph) const {
    if (glyph < firstGlyph || glyph - firstGlyph >= entryCount) {
        return 0;
    }
    return table.u16(format1HeaderSize + 2 * static_cast<std::uint64_t>(glyph - firstGlyph));
}

// The first range ending at or past the glyph; its class if it starts at or before it.
std::uint16_t ClassDef::format2Class(std::uint16_t glyph) const {
    std::uint32_t low = 0;
    std::uint32_t high = entryCount;
    while (low < high) {
        const std::uint32_t middle = low + (high - low) / 2;
        if (table.u16(format2HeaderSize + classRangeSize * middle + 2) < glyph) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    if (low == entryCount) {
        return 0;
    }
    const std::uint64_t at = format2HeaderSize + classRangeSize * low;
    return glyph < table.u16(at) ? 0 : table.u16(at + 4);
}

} // namespace text
