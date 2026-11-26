#include "text/kern_table.h"

namespace text {

namespace {

// Microsoft's header: version (0), nTables, both u16; each subtable's: version, length (u16), then the coverage
// field's high byte, the format, and its low byte, the flags. Apple's: version (1.0), nTables, both u32; each
// subtable's: length (u32), coverage's high byte (flags), its low byte (format), tupleIndex. HarfBuzz reads both
// (hb-ot-kern-table.hh: KernOT, KernAAT).
struct Layout {
    std::uint64_t tableHeaderSize = 0;
    std::uint64_t subtableHeaderSize = 0;
    bool apple = false;
};

constexpr Layout microsoftLayout{.tableHeaderSize = 4, .subtableHeaderSize = 6, .apple = false};
constexpr Layout appleLayout{.tableHeaderSize = 8, .subtableHeaderSize = 8, .apple = true};

// Format 0's nPairs, searchRange, entrySelector, rangeShift; the search fields are not read, the binary search
// needing only the count.
constexpr std::uint64_t format0HeaderSize = 8;
// left, right, value.
constexpr std::uint64_t pairSize = 6;

// Microsoft's flags: horizontal 0x01, minimum 0x02, cross-stream 0x04, override 0x08. Apple's: vertical 0x80,
// cross-stream 0x40, variation 0x20.
constexpr std::uint8_t microsoftHorizontal = 0x01;
constexpr std::uint8_t microsoftCrossStream = 0x04;
constexpr std::uint8_t appleVertical = 0x80;
constexpr std::uint8_t appleCrossStream = 0x40;
constexpr std::uint8_t appleVariation = 0x20;

struct SubtableHeader {
    std::uint32_t length = 0;
    std::uint8_t format = 0;
    std::uint8_t flags = 0;
};

SubtableHeader headerAt(base::ByteView header, const Layout& layout) {
    if (layout.apple) {
        return {.length = header.u32(0), .format = header.u8(5), .flags = header.u8(4)};
    }
    return {.length = header.u16(2), .format = header.u8(4), .flags = header.u8(5)};
}

// Whether the subtable kerns horizontal text along the line, as HarfBuzz runs it (KerxTable::apply): vertical ones
// are for vertical text, Apple's variation ones are not read, and minimum and override are not read either.
// Cross-stream ones move glyphs across the line, which HarfBuzz skips beside GPOS and we skip always: no font on
// Windows has one (docs/research/KERNING.md).
bool kernsHorizontally(std::uint8_t flags, const Layout& layout) {
    if (layout.apple) {
        return (flags & (appleVertical | appleCrossStream | appleVariation)) == 0;
    }
    return (flags & microsoftHorizontal) != 0 && (flags & microsoftCrossStream) == 0;
}

bool isCrossStream(std::uint8_t flags, const Layout& layout) {
    return (flags & (layout.apple ? appleCrossStream : microsoftCrossStream)) != 0;
}

// Format 1, a state machine (KerxSubTableFormat1).
constexpr std::uint8_t stateMachineFormat = 1;

std::uint32_t keyAt(base::ByteView pairs, std::uint64_t index) {
    return pairs.u32(pairSize * index);
}

// Format 0 (kern #format-0): the pairs inside the subtable's length, unless it is the last, whose length is not read
// (HarfBuzz: "we just ignore the length for the last subtable", as Calibri's pass 64 KB), and inside the table;
// sorted by left then right, checked strictly increasing, so the binary search finds a pair once.
std::optional<base::ByteView> format0Pairs(base::ByteView table, std::uint64_t at, std::uint32_t length, bool last,
                                           const Layout& layout) {
    const std::uint64_t bodyAt = at + layout.subtableHeaderSize;
    const auto body = table.slice(bodyAt, format0HeaderSize);
    if (!body) {
        return std::nullopt;
    }
    const std::uint16_t pairCount = body->u16(0);
    const std::uint64_t size = layout.subtableHeaderSize + format0HeaderSize + pairSize * pairCount;
    if (!last && size > length) {
        return std::nullopt;
    }
    const auto pairs = table.slice(bodyAt + format0HeaderSize, pairSize * pairCount);
    if (!pairs) {
        return std::nullopt;
    }
    for (std::uint64_t index = 1; index < pairCount; ++index) {
        if (keyAt(*pairs, index) <= keyAt(*pairs, index - 1)) {
            return std::nullopt;
        }
    }
    return pairs;
}

} // namespace

KernSubtable::KernSubtable(base::ByteView pairs, std::uint16_t pairTotal) : pairs(pairs), pairTotal(pairTotal) {}

// A binary search on left << 16 | right, the order the spec sorts pairs in.
std::optional<std::int16_t> KernSubtable::value(std::uint16_t left, std::uint16_t right) const {
    const std::uint32_t key = std::uint32_t{left} << 16 | right;
    std::uint32_t low = 0;
    std::uint32_t high = pairTotal;
    while (low < high) {
        const std::uint32_t middle = low + (high - low) / 2;
        const std::uint32_t middleKey = keyAt(pairs, middle);
        if (middleKey == key) {
            return pairs.i16(pairSize * middle + 4);
        }
        if (middleKey < key) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return std::nullopt;
}

std::optional<PairAdjustment> KernSubtable::adjustment(std::uint16_t left, std::uint16_t right) const {
    const auto found = value(left, right);
    if (!found) {
        return std::nullopt;
    }
    const std::int32_t firstHalf = std::int32_t{*found} >> 1;
    const std::int32_t secondHalf = *found - firstHalf;
    return PairAdjustment{
        .first = {.xAdvance = firstHalf},
        .second = {.xPlacement = secondHalf, .xAdvance = secondHalf},
        .positionsSecond = false,
    };
}

// The subtables one after another, each found at the last one's start plus its length.
std::expected<KernTable, FontError> readKernTable(const Font& font) {
    const auto table = font.directory.find(tagOf("kern"));
    if (!table) {
        return std::unexpected(FontError::MissingTable);
    }
    if (table->size() < 2) {
        return std::unexpected(FontError::BadKern);
    }
    const bool microsoft = table->u16(0) == 0;
    const bool apple = table->size() >= 4 && table->u32(0) == 0x00010000;
    const Layout& layout = microsoft ? microsoftLayout : appleLayout;
    const auto header = table->slice(0, layout.tableHeaderSize);
    if ((!microsoft && !apple) || !header) {
        return std::unexpected(FontError::BadKern);
    }
    const std::uint32_t subtableCount = layout.apple ? header->u32(4) : header->u16(2);
    KernTable kern;
    std::uint64_t at = layout.tableHeaderSize;
    // Each pass moves past a whole subtable header, so the loop ends within the table whatever the count says.
    for (std::uint32_t index = 0; index < subtableCount; ++index) {
        const auto subtableHeader = table->slice(at, layout.subtableHeaderSize);
        if (!subtableHeader) {
            break;
        }
        const SubtableHeader fields = headerAt(*subtableHeader, layout);
        const bool last = index + 1 == subtableCount;
        if (!last && fields.length < layout.subtableHeaderSize) {
            break;
        }
        kern.hasStateMachine = kern.hasStateMachine || fields.format == stateMachineFormat;
        kern.hasCrossStream = kern.hasCrossStream || isCrossStream(fields.flags, layout);
        if (fields.format == 0 && kernsHorizontally(fields.flags, layout)) {
            if (const auto pairs = format0Pairs(*table, at, fields.length, last, layout)) {
                kern.subtables.push_back(KernSubtable(*pairs, static_cast<std::uint16_t>(pairs->size() / pairSize)));
            }
        }
        at += fields.length;
    }
    return kern;
}

} // namespace text
