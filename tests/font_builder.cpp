#include "font_builder.h"

#include <algorithm>
#include <bit>
#include <stdexcept>

namespace test {

ByteWriter& ByteWriter::u8(std::uint8_t value) {
    bytes.push_back(value);
    return *this;
}

ByteWriter& ByteWriter::u16(std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
    bytes.push_back(static_cast<std::uint8_t>(value));
    return *this;
}

ByteWriter& ByteWriter::i16(std::int16_t value) {
    return u16(std::bit_cast<std::uint16_t>(value));
}

ByteWriter& ByteWriter::u32(std::uint32_t value) {
    u16(static_cast<std::uint16_t>(value >> 16));
    return u16(static_cast<std::uint16_t>(value));
}

ByteWriter& ByteWriter::tag(std::string_view name) {
    if (name.size() != 4) {
        throw std::invalid_argument("a tag is four characters, not \"" + std::string(name) + "\"");
    }
    for (char character : name) {
        bytes.push_back(static_cast<std::uint8_t>(character));
    }
    return *this;
}

ByteWriter& ByteWriter::zeros(std::size_t count) {
    bytes.insert(bytes.end(), count, 0);
    return *this;
}

namespace {

constexpr std::size_t directoryHeaderSize = 12;
constexpr std::size_t tableRecordSize = 16;

std::size_t paddedSize(std::size_t size) {
    return (size + 3) / 4 * 4;
}

// The sum of the table as big-endian 32-bit numbers, zero-padded to a multiple of 4 (OpenType, "Calculating
// checksums").
std::uint32_t checksumOf(const std::vector<std::uint8_t>& bytes) {
    std::uint32_t sum = 0;
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        sum += static_cast<std::uint32_t>(bytes[index]) << (24 - 8 * (index % 4));
    }
    return sum;
}

// The search fields as the spec defines them: searchRange is 16 times the largest power of two at most numTables.
void writeDirectoryHeader(ByteWriter& writer, std::uint32_t sfntVersion, std::size_t numTables) {
    std::uint16_t entrySelector = 0;
    while ((std::size_t{2} << entrySelector) <= numTables) {
        ++entrySelector;
    }
    const auto searchRange = static_cast<std::uint16_t>(tableRecordSize << entrySelector);
    writer.u32(sfntVersion).u16(static_cast<std::uint16_t>(numTables)).u16(searchRange).u16(entrySelector);
    writer.u16(static_cast<std::uint16_t>(numTables * tableRecordSize - searchRange));
}

// The fonts' directories from start on, then all their tables, each font's offsets counted from the file's start.
std::vector<std::uint8_t> directoriesAndTables(const std::vector<std::vector<FontTable>>& fonts,
                                               std::uint32_t sfntVersion, ByteWriter writer) {
    std::size_t tableOffset = writer.bytes.size();
    for (const auto& tables : fonts) {
        tableOffset += directoryHeaderSize + tableRecordSize * tables.size();
    }
    for (const auto& tables : fonts) {
        writeDirectoryHeader(writer, sfntVersion, tables.size());
        for (const FontTable& table : tables) {
            writer.tag(table.tag).u32(checksumOf(table.bytes));
            writer.u32(static_cast<std::uint32_t>(tableOffset)).u32(static_cast<std::uint32_t>(table.bytes.size()));
            tableOffset += paddedSize(table.bytes.size());
        }
    }
    for (const auto& tables : fonts) {
        for (const FontTable& table : tables) {
            writer.bytes.insert(writer.bytes.end(), table.bytes.begin(), table.bytes.end());
            writer.zeros(paddedSize(table.bytes.size()) - table.bytes.size());
        }
    }
    return writer.bytes;
}

// The bytes cut or zero-padded to size, so a test can make a table short or long.
std::vector<std::uint8_t> sized(ByteWriter writer, std::size_t size) {
    writer.bytes.resize(size, 0);
    return writer.bytes;
}

} // namespace

std::vector<std::uint8_t> fontFile(const std::vector<FontTable>& tables, std::uint32_t sfntVersion) {
    return directoriesAndTables({tables}, sfntVersion, ByteWriter{});
}

std::vector<std::uint8_t> collectionFile(const std::vector<std::vector<FontTable>>& fonts) {
    ByteWriter header;
    header.tag("ttcf").u16(1).u16(0).u32(static_cast<std::uint32_t>(fonts.size()));
    std::size_t directoryOffset = 12 + 4 * fonts.size();
    for (const auto& tables : fonts) {
        header.u32(static_cast<std::uint32_t>(directoryOffset));
        directoryOffset += directoryHeaderSize + tableRecordSize * tables.size();
    }
    return directoriesAndTables(fonts, 0x00010000, header);
}

// Offsets as in the spec's table (https://learn.microsoft.com/en-us/typography/opentype/spec/head).
FontTable headTable(const HeadFields& fields) {
    ByteWriter writer;
    writer.u16(1).u16(0).u32(0x00010000).u32(0).u32(fields.magicNumber).u16(0).u16(fields.unitsPerEm);
    writer.zeros(16).i16(10).i16(-200).i16(510).i16(800).u16(0).u16(3).i16(2);
    writer.i16(fields.indexToLocFormat).i16(0);
    return {.tag = "head", .bytes = sized(writer, fields.size)};
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/hhea
FontTable hheaTable(const HheaFields& fields) {
    ByteWriter writer;
    writer.u16(1).u16(0).i16(810).i16(-190).i16(33).u16(600);
    writer.zeros(22).u16(fields.numberOfHMetrics);
    return {.tag = "hhea", .bytes = sized(writer, fields.size)};
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/maxp
FontTable maxpTable(const MaxpFields& fields) {
    ByteWriter writer;
    // maxPoints 3, maxContours 1, no composites; eight hinting maxima; maxComponentDepth 1.
    writer.u32(fields.version).u16(fields.numGlyphs).u16(3).u16(1).u16(0).u16(0).zeros(16).u16(1);
    return {.tag = "maxp", .bytes = sized(writer, fields.size)};
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/os2
FontTable os2Table(const Os2Fields& fields) {
    ByteWriter writer;
    writer.u16(fields.version).i16(550).u16(500).u16(5).u16(0).zeros(52).u16(0x40).u16(0x20).u16(0x41);
    writer.i16(780).i16(-220).i16(44).u16(900).u16(300).u32(1).u32(0);
    writer.i16(fields.sxHeight).i16(fields.sCapHeight).u16(0).u16(0x20).u16(2).u16(0).u16(0);
    return {.tag = "OS/2", .bytes = sized(writer, fields.size)};
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/cmap#format-4-segment-mapping-to-delta-values
std::vector<std::uint8_t> format4Subtable(const std::vector<Format4Segment>& segments) {
    const auto segCount = static_cast<std::uint16_t>(segments.size());
    std::size_t glyphCount = 0;
    for (const Format4Segment& segment : segments) {
        glyphCount += segment.glyphs.size();
    }
    std::uint16_t entrySelector = 0;
    while ((2u << entrySelector) <= segCount) {
        ++entrySelector;
    }
    const auto searchRange = static_cast<std::uint16_t>(2u << entrySelector);
    ByteWriter writer;
    writer.u16(4).u16(static_cast<std::uint16_t>(16 + 8 * segCount + 2 * glyphCount)).u16(0);
    writer.u16(static_cast<std::uint16_t>(2 * segCount)).u16(searchRange).u16(entrySelector);
    writer.u16(static_cast<std::uint16_t>(2 * segCount - searchRange));
    for (const Format4Segment& segment : segments) {
        writer.u16(segment.endCode);
    }
    writer.u16(0);
    for (const Format4Segment& segment : segments) {
        writer.u16(segment.startCode);
    }
    for (const Format4Segment& segment : segments) {
        writer.i16(segment.idDelta);
    }
    // From each idRangeOffset entry to its segment's first glyph: past the rest of the entries, then past the glyphs
    // of the segments before.
    std::size_t glyphsBefore = 0;
    for (std::size_t index = 0; index < segments.size(); ++index) {
        const bool usesGlyphs = !segments[index].glyphs.empty();
        writer.u16(usesGlyphs ? static_cast<std::uint16_t>(2 * (segCount - index) + 2 * glyphsBefore) : 0);
        glyphsBefore += segments[index].glyphs.size();
    }
    for (const Format4Segment& segment : segments) {
        for (std::uint16_t glyph : segment.glyphs) {
            writer.u16(glyph);
        }
    }
    return writer.bytes;
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/cmap#format-12-segmented-coverage
std::vector<std::uint8_t> format12Subtable(const std::vector<Format12Group>& groups) {
    ByteWriter writer;
    writer.u16(12).u16(0).u32(static_cast<std::uint32_t>(16 + 12 * groups.size())).u32(0);
    writer.u32(static_cast<std::uint32_t>(groups.size()));
    for (const Format12Group& group : groups) {
        writer.u32(group.startCharCode).u32(group.endCharCode).u32(group.startGlyphID);
    }
    return writer.bytes;
}

// https://learn.microsoft.com/en-us/typography/opentype/spec/cmap#cmap-header
FontTable cmapTable(const std::vector<CmapRecord>& records) {
    ByteWriter writer;
    writer.u16(0).u16(static_cast<std::uint16_t>(records.size()));
    std::size_t subtableOffset = 4 + 8 * records.size();
    for (const CmapRecord& record : records) {
        writer.u16(record.platformID).u16(record.encodingID).u32(static_cast<std::uint32_t>(subtableOffset));
        subtableOffset += record.subtable.size();
    }
    for (const CmapRecord& record : records) {
        writer.bytes.insert(writer.bytes.end(), record.subtable.begin(), record.subtable.end());
    }
    return {.tag = "cmap", .bytes = writer.bytes};
}

std::vector<FontTable> minimalFont() {
    return {headTable(), hheaTable(), maxpTable()};
}

std::vector<FontTable> withTable(std::vector<FontTable> tables, FontTable table) {
    auto sameOrAfter = std::ranges::find_if(tables, [&](const FontTable& other) { return other.tag >= table.tag; });
    if (sameOrAfter != tables.end() && sameOrAfter->tag == table.tag) {
        *sameOrAfter = std::move(table);
    } else {
        tables.insert(sameOrAfter, std::move(table));
    }
    return tables;
}

std::vector<FontTable> withoutTable(std::vector<FontTable> tables, std::string_view tag) {
    std::erase_if(tables, [&](const FontTable& table) { return table.tag == tag; });
    return tables;
}

} // namespace test
