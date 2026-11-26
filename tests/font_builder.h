#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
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

struct GlyphPoint {
    std::int32_t x = 0;
    std::int32_t y = 0;
    bool onCurve = true;
};

// A simple glyph of these contours, coordinates encoded as fonts do: a delta of 0 as "same", under 256 as a byte with
// its sign in the flag, else 16 bits; equal flags in a row joined by the repeat flag. The box is left zero.
std::vector<std::uint8_t> simpleGlyph(const std::vector<std::vector<GlyphPoint>>& contours,
                                      std::uint16_t instructionLength = 0);

// One component of a composite glyph. Arguments are an x, y offset, or with matchPoints the composite's point and the
// component's point to put on it; bytes when they fit, else 16 bits. At most one of the transforms.
struct Component {
    std::uint16_t glyph = 0;
    std::int32_t argument1 = 0;
    std::int32_t argument2 = 0;
    bool matchPoints = false;
    bool forceWords = false;
    std::optional<double> scale = std::nullopt;
    std::optional<std::array<double, 2>> xyScale = std::nullopt;
    // xscale, scale01, scale10, yscale, as the spec orders them.
    std::optional<std::array<double, 4>> twoByTwo = std::nullopt;
    bool scaledComponentOffset = false;
};

std::vector<std::uint8_t> compositeGlyph(const std::vector<Component>& components);

// loca for these offsets: format 0 halves them into 16 bits, format 1 keeps 32.
FontTable locaTable(const std::vector<std::uint32_t>& offsets, std::int16_t indexToLocFormat);

// A font of these glyphs: glyf (unpadded, so a glyph cut short stays short; padded to 2 bytes for format 0, whose
// offsets are halved), loca in the format given, hmtx with glyph i's advance
// 100 + i and side bearing i (the last metricsCount - 1 glyphs share the last advance when metricsCount is less),
// maxp and hhea to match.
std::vector<FontTable> fontWithGlyphs(const std::vector<std::vector<std::uint8_t>>& glyphs,
                                      std::int16_t indexToLocFormat = 1, std::uint16_t metricsCount = 0);

// A range of glyphs, startGlyphID to endGlyphID, and the number that goes with it: Coverage format 2's
// startCoverageIndex or ClassDef format 2's class.
struct GlyphRange {
    std::uint16_t startGlyph = 0;
    std::uint16_t endGlyph = 0;
    std::uint16_t value = 0;
};

// Coverage and ClassDef tables of the entries as given, not sorted, so a test can break the order.
std::vector<std::uint8_t> coverageFormat1(const std::vector<std::uint16_t>& glyphs);
std::vector<std::uint8_t> coverageFormat2(const std::vector<GlyphRange>& ranges);
std::vector<std::uint8_t> classDefFormat1(std::uint16_t startGlyph, const std::vector<std::uint16_t>& classes);
std::vector<std::uint8_t> classDefFormat2(const std::vector<GlyphRange>& ranges);

// GDEF version 1.0 (or majorVersion given), its glyph class definition right after the 12-byte header, or a null
// offset without one.
FontTable gdefTable(const std::vector<std::uint8_t>& glyphClassDef, std::uint16_t majorVersion = 1);

// A script of a GPOS or GSUB table: its tag and its default language system's feature indices, or none.
struct LayoutScript {
    std::string tag;
    std::optional<std::vector<std::uint16_t>> defaultFeatures = std::nullopt;
};

struct LayoutFeature {
    std::string tag;
    std::vector<std::uint16_t> lookups = {};
};

// A lookup: its subtables written after its header in order; a markFilteringSet is written whatever the flag says.
struct LayoutLookup {
    std::uint16_t type = 2;
    std::uint16_t flag = 0;
    std::vector<std::vector<std::uint8_t>> subtables = {};
    std::optional<std::uint16_t> markFilteringSet = std::nullopt;
};

// A GPOS (or GSUB, by tag) version 1.0: the header, then the ScriptList, FeatureList and LookupList one after the
// other, each table after its list's records.
FontTable layoutTable(const std::vector<LayoutScript>& scripts, const std::vector<LayoutFeature>& features,
                      const std::vector<LayoutLookup>& lookups, std::string tag = "GPOS");

// An Extension subtable, format 1, pointing at the subtable right after its 8 bytes.
std::vector<std::uint8_t> extensionSubtable(std::uint16_t extensionLookupType,
                                            const std::vector<std::uint8_t>& subtable);

// The least a font needs to open: head, hhea and maxp, sorted by tag.
std::vector<FontTable> minimalFont();

// The tables with table in place of the one of its tag, or added where its tag sorts.
std::vector<FontTable> withTable(std::vector<FontTable> tables, FontTable table);

// The tables without the one of this tag.
std::vector<FontTable> withoutTable(std::vector<FontTable> tables, std::string_view tag);

} // namespace test
