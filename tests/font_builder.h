#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Font files written byte by byte, for the font tests: broken ones above all, which no font tool would write.
namespace test {

// Big-endian numbers appended in order, as font files store them.
struct ByteWriter {
    std::vector<std::uint8_t> bytes;

    ByteWriter& u8(std::uint8_t value);
    ByteWriter& u16(std::uint16_t value);
    ByteWriter& i16(std::int16_t value);
    ByteWriter& u32(std::uint32_t value);
    // Four characters as one 32-bit tag ("head").
    ByteWriter& tag(std::string_view name);
    ByteWriter& zeros(std::size_t count);
};

struct FontTable {
    std::string tag;
    std::vector<std::uint8_t> bytes;
};

// A font file holding the tables in the order given (sorted by tag, as the spec asks, unless a test means otherwise),
// each on a 4-byte boundary, the directory's search fields and checksums as the spec computes them.
std::vector<std::uint8_t> fontFile(const std::vector<FontTable>& tables, std::uint32_t sfntVersion = 0x00010000);

// A collection ("ttcf", version 1.0) of the fonts given, each with its own directory and tables.
std::vector<std::uint8_t> collectionFile(const std::vector<std::vector<FontTable>>& fonts);

// The few fields of each table a test changes; every other field is zero. Sizes are the bytes written, so a test can
// cut a table short.
struct HeadFields {
    std::uint32_t magicNumber = 0x5F0F3CF5;
    std::uint16_t unitsPerEm = 1000;
    std::int16_t indexToLocFormat = 0;
    std::size_t size = 54;
};

struct HheaFields {
    std::uint16_t numberOfHMetrics = 2;
    std::size_t size = 36;
};

struct MaxpFields {
    std::uint32_t version = 0x00010000;
    std::uint16_t numGlyphs = 2;
    std::size_t size = 32;
};

struct Os2Fields {
    std::uint16_t version = 4;
    std::int16_t sxHeight = 480;
    std::int16_t sCapHeight = 690;
    std::size_t size = 96;
};

FontTable headTable(const HeadFields& fields = {});
FontTable hheaTable(const HheaFields& fields = {});
FontTable maxpTable(const MaxpFields& fields = {});
FontTable os2Table(const Os2Fields& fields = {});

// A format 4 segment: startCode to endCode, each plus idDelta; with glyphs (one a character), idRangeOffset points
// at them instead, as the spec's second form.
struct Format4Segment {
    std::uint16_t startCode = 0;
    std::uint16_t endCode = 0;
    std::int16_t idDelta = 0;
    std::vector<std::uint16_t> glyphs = {};
};

struct Format12Group {
    std::uint32_t startCharCode = 0;
    std::uint32_t endCharCode = 0;
    std::uint32_t startGlyphID = 0;
};

// The segments as given, not sorted or completed with 0xFFFF, so a test can break either.
std::vector<std::uint8_t> format4Subtable(const std::vector<Format4Segment>& segments);
std::vector<std::uint8_t> format12Subtable(const std::vector<Format12Group>& groups);

struct CmapRecord {
    std::uint16_t platformID = 3;
    std::uint16_t encodingID = 1;
    std::vector<std::uint8_t> subtable;
};

// A cmap of the records in the order given, each subtable after the records.
FontTable cmapTable(const std::vector<CmapRecord>& records);

// The least a font needs to open: head, hhea and maxp, sorted by tag.
std::vector<FontTable> minimalFont();

// The tables with table in place of the one of its tag, or added where its tag sorts.
std::vector<FontTable> withTable(std::vector<FontTable> tables, FontTable table);

// The tables without the one of this tag.
std::vector<FontTable> withoutTable(std::vector<FontTable> tables, std::string_view tag);

} // namespace test
