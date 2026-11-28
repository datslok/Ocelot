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
    std::int16_t ascender = 810;
    std::int16_t descender = -190;
    std::int16_t lineGap = 33;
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
    std::uint16_t fsSelection = 0x40;
    std::int16_t sTypoAscender = 780;
    std::int16_t sTypoDescender = -220;
    std::int16_t sTypoLineGap = 44;
    std::uint16_t usWinAscent = 900;
    std::uint16_t usWinDescent = 300;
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

// GDEF's parts a test sets; an empty class definition is written as a null offset, as are mark glyph sets without a
// value. The header is version 1.0's 12 bytes, 1.2's 14 or 1.3's 18 by minorVersion; markGlyphSets are written
// whatever it says.
struct GdefFields {
    std::vector<std::uint8_t> glyphClassDef = {};
    std::vector<std::uint8_t> markAttachClassDef = {};
    // Each set's Coverage table, after the MarkGlyphSets header and its Offset32s.
    std::optional<std::vector<std::vector<std::uint8_t>>> markGlyphSets = std::nullopt;
    std::uint16_t majorVersion = 1;
    std::uint16_t minorVersion = 0;
};

// GDEF of these fields, each table after the header in the order above.
FontTable gdefTable(const GdefFields& fields);

// A language system of a script other than its default: its tag, feature indices and required feature (0xFFFF for
// none).
struct LayoutLanguage {
    std::string tag;
    std::vector<std::uint16_t> features = {};
    std::uint16_t requiredFeature = 0xFFFF;
};

// A script of a GPOS or GSUB table: its tag, its default language system's feature indices (or none) and required
// feature, and its other language systems, in the order given.
struct LayoutScript {
    std::string tag;
    std::optional<std::vector<std::uint16_t>> defaultFeatures = std::nullopt;
    std::uint16_t defaultRequiredFeature = 0xFFFF;
    std::vector<LayoutLanguage> languages = {};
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

// A condition of a FeatureVariationRecord: format 1's axis range in F2DOT14, or another format's bare header.
struct LayoutCondition {
    std::uint16_t format = 1;
    std::uint16_t axis = 0;
    std::int16_t minimum = 0;
    std::int16_t maximum = 0;
};

// A FeatureTableSubstitutionRecord: the feature index and its alternate feature's lookups.
struct LayoutSubstitution {
    std::uint16_t feature = 0;
    std::vector<std::uint16_t> lookups = {};
};

struct LayoutVariation {
    std::vector<LayoutCondition> conditions = {};
    std::vector<LayoutSubstitution> substitutions = {};
};

// A GPOS (or GSUB, by tag): the header, then the ScriptList, FeatureList and LookupList one after the other, each
// table after its list's records. Version 1.0, or 1.1 with these feature variations after the lists when any.
FontTable layoutTable(const std::vector<LayoutScript>& scripts, const std::vector<LayoutFeature>& features,
                      const std::vector<LayoutLookup>& lookups, std::string tag = "GPOS",
                      const std::vector<LayoutVariation>& variations = {});

// An Extension subtable, format 1, pointing at the subtable right after its 8 bytes.
std::vector<std::uint8_t> extensionSubtable(std::uint16_t extensionLookupType,
                                            const std::vector<std::uint8_t>& subtable);

// A ValueRecord's numbers (https://learn.microsoft.com/en-us/typography/opentype/spec/gpos#value-record): a pair
// subtable writes those its value format names, in the spec's order, and a null offset for each device bit.
struct PairValue {
    std::int16_t xPlacement = 0;
    std::int16_t yPlacement = 0;
    std::int16_t xAdvance = 0;
    std::int16_t yAdvance = 0;
};

// A PairValueRecord of format 1: the second glyph and both glyphs' values.
struct PairRecord {
    std::uint16_t secondGlyph = 0;
    PairValue first = {};
    PairValue second = {};
};

// Pair adjustment format 1: the header and its PairSet offsets, the Coverage after them, then each PairSet, its
// records as given (not sorted, so a test can break the order).
std::vector<std::uint8_t> pairPosFormat1(std::uint16_t valueFormat1, std::uint16_t valueFormat2,
                                         const std::vector<std::uint8_t>& coverage,
                                         const std::vector<std::vector<PairRecord>>& pairSets);

// Pair adjustment format 2: the header and the class1Count by class2Count matrix (row by row, each cell the first
// glyph's value then the second's), then the Coverage and the two ClassDefs.
struct PairPosFormat2 {
    std::uint16_t valueFormat1 = 0x0004;
    std::uint16_t valueFormat2 = 0;
    std::vector<std::uint8_t> coverage = {};
    std::vector<std::uint8_t> classDef1 = {};
    std::vector<std::uint8_t> classDef2 = {};
    std::uint16_t class1Count = 0;
    std::uint16_t class2Count = 0;
    std::vector<std::array<PairValue, 2>> matrix = {};
};

std::vector<std::uint8_t> pairPosFormat2(const PairPosFormat2& fields);

// Single substitution format 1: the 6-byte header, then the Coverage; each covered glyph becomes itself plus the
// delta.
std::vector<std::uint8_t> singleSubstFormat1(const std::vector<std::uint8_t>& coverage, std::int16_t deltaGlyphID);

// Single substitution format 2: the header and the substitutes as given, then the Coverage.
std::vector<std::uint8_t> singleSubstFormat2(const std::vector<std::uint8_t>& coverage,
                                             const std::vector<std::uint16_t>& substitutes);

// One Ligature table: its glyph and the components after the first; componentCount as the components say unless
// given, so a test can break it.
struct LigatureEntry {
    std::uint16_t glyph = 0;
    std::vector<std::uint16_t> laterComponents = {};
    std::optional<std::uint16_t> componentCount = std::nullopt;
};

// Ligature substitution format 1: the header and its LigatureSet offsets, the Coverage, then each LigatureSet (its
// count and Ligature offsets) followed by its Ligatures.
std::vector<std::uint8_t> ligatureSubstFormat1(const std::vector<std::uint8_t>& coverage,
                                               const std::vector<std::vector<LigatureEntry>>& sets);

// Multiple substitution format 1: the header and its Sequence offsets, the Coverage, then each Sequence as given.
std::vector<std::uint8_t> multipleSubstFormat1(const std::vector<std::uint8_t>& coverage,
                                               const std::vector<std::vector<std::uint16_t>>& sequences);

struct KernPair {
    std::uint16_t left = 0;
    std::uint16_t right = 0;
    std::int16_t value = 0;
};

// One kern subtable: format 0's pairs as given (not sorted, so a test can break the order), or for another format
// these bytes after the header; the length as the pairs' size unless given.
struct KernSubtableFields {
    std::uint8_t format = 0;
    // Microsoft's low byte (horizontal 0x01, minimum 0x02, cross-stream 0x04, override 0x08), or Apple's (vertical
    // 0x80, cross-stream 0x40, variation 0x20).
    std::uint8_t coverage = 0x01;
    std::vector<KernPair> pairs = {};
    std::vector<std::uint8_t> otherFormat = {};
    std::optional<std::uint32_t> length = std::nullopt;
};

// A kern table of these subtables one after the other: Microsoft's header (version 0, 16-bit counts and lengths) or
// Apple's (version 1.0, 32-bit).
FontTable kernTable(const std::vector<KernSubtableFields>& subtables, bool apple = false);

// The least a font needs to open: head, hhea and maxp, sorted by tag.
std::vector<FontTable> minimalFont();

// The tables with table in place of the one of its tag, or added where its tag sorts.
std::vector<FontTable> withTable(std::vector<FontTable> tables, FontTable table);

// The tables without the one of this tag.
std::vector<FontTable> withoutTable(std::vector<FontTable> tables, std::string_view tag);

// A font file's tables, each a copy of its bytes, as fontFile takes them, so a test can drop or change one of a real
// font. A font that does not open throws std::invalid_argument.
std::vector<FontTable> tablesOf(const std::vector<std::uint8_t>& fontBytes);

} // namespace test
