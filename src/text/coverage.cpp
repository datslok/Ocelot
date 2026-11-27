#include "text/coverage.h"

namespace text {

namespace {

// format, then glyphCount or rangeCount.
constexpr std::uint64_t headerSize = 4;
// startGlyphID, endGlyphID, startCoverageIndex.
constexpr std::uint64_t rangeRecordSize = 6;

// Format 1 (#coverage-format-1): "glyph IDs in numerical order", checked strictly increasing, so a glyph appears once
// and the binary search finds it.
std::expected<std::uint32_t, FontError> checkFormat1(base::ByteView table, std::uint16_t glyphCount) {
    for (std::uint32_t index = 1; index < glyphCount; ++index) {
        if (table.u16(headerSize + 2 * index) <= table.u16(headerSize + 2 * (index - 1))) {
            return std::unexpected(FontError::BadCoverage);
        }
    }
    return glyphCount;
}

// Format 2 (#coverage-format-2): ranges "ordered by startGlyphID", each start at most its end, apart from the one
// before; each startCoverageIndex the count of glyphs before it, which the spec describes and every font on Windows
// keeps (docs/research/FONTS.md), so the indices run 0, 1, 2... without a gap or a repeat.
std::expected<std::uint32_t, FontError> checkFormat2(base::ByteView table, std::uint16_t rangeCount) {
    std::uint32_t coveredCount = 0;
    for (std::uint32_t index = 0; index < rangeCount; ++index) {
        const std::uint64_t at = headerSize + rangeRecordSize * index;
        const std::uint16_t startGlyph = table.u16(at);
        const std::uint16_t endGlyph = table.u16(at + 2);
        const bool afterPrevious = index == 0 || startGlyph > table.u16(at - rangeRecordSize + 2);
        if (startGlyph > endGlyph || !afterPrevious || table.u16(at + 4) != coveredCount) {
            return std::unexpected(FontError::BadCoverage);
        }
        coveredCount += endGlyph - startGlyph + 1u;
    }
    return coveredCount;
}

} // namespace

Coverage::Coverage(base::ByteView table, std::uint16_t format, std::uint16_t entryCount, std::uint32_t coveredCount)
    : table(table), format(format), entryCount(entryCount), coveredCount(coveredCount) {}

std::expected<Coverage, FontError> Coverage::read(base::ByteView fromOffset) {
    const auto header = fromOffset.slice(0, headerSize);
    if (!header) {
        return std::unexpected(FontError::BadCoverage);
    }
    const std::uint16_t format = header->u16(0);
    const std::uint16_t entryCount = header->u16(2);
    if (format != 1 && format != 2) {
        return std::unexpected(FontError::BadCoverage);
    }
    const std::uint64_t entrySize = format == 1 ? 2 : rangeRecordSize;
    const auto table = fromOffset.slice(0, headerSize + entrySize * entryCount);
    if (!table) {
        return std::unexpected(FontError::BadCoverage);
    }
    const auto coveredCount = format == 1 ? checkFormat1(*table, entryCount) : checkFormat2(*table, entryCount);
    if (!coveredCount) {
        return std::unexpected(coveredCount.error());
    }
    return Coverage(*table, format, entryCount, *coveredCount);
}

// A binary search for the first entry ending at or past the glyph (a format 1 glyph is its own end); it covers the
// glyph if it starts at or before it. Format 1's index is the entry's place, format 2's its startCoverageIndex plus
// the distance into the range.
std::optional<std::uint32_t> Coverage::indexOf(std::uint16_t glyph) const {
    const std::uint64_t entrySize = format == 1 ? 2 : rangeRecordSize;
    const std::uint64_t endAt = format == 1 ? 0 : 2;
    std::uint32_t low = 0;
    std::uint32_t high = entryCount;
    while (low < high) {
        const std::uint32_t middle = low + (high - low) / 2;
        if (table.u16(headerSize + entrySize * middle + endAt) < glyph) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    if (low == entryCount) {
        return std::nullopt;
    }
    const std::uint64_t at = headerSize + entrySize * low;
    const std::uint16_t startGlyph = table.u16(at);
    if (glyph < startGlyph) {
        return std::nullopt;
    }
    return format == 1 ? low : table.u16(at + 4) + static_cast<std::uint32_t>(glyph - startGlyph);
}

void Coverage::addTo(GlyphDigest& digest) const {
    const std::uint64_t entrySize = format == 1 ? 2 : rangeRecordSize;
    for (std::uint32_t index = 0; index < entryCount; ++index) {
        const std::uint64_t at = headerSize + entrySize * index;
        if (format == 1) {
            digest.add(table.u16(at));
        } else {
            digest.addRange(table.u16(at), table.u16(at + 2));
        }
    }
}

} // namespace text
