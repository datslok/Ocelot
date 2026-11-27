#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The dumps tools/dump_font.py writes from what fontTools reads in a font (docs/architecture/text.md), read back as
// the font tests' answers.
namespace test {

struct DumpedTable {
    std::string tag;
    std::uint32_t checksum = 0;
    std::uint32_t offset = 0;
    std::uint32_t length = 0;
};

struct DumpedSubtable {
    std::uint16_t platformID = 0;
    std::uint16_t encodingID = 0;
    std::uint16_t format = 0;
};

struct DumpedMapping {
    char32_t codePoint = 0;
    std::uint16_t glyph = 0;
};

// A glyph as fontTools reads it: hmtx's metrics, the flattened outline's size, and its path as text, "M 0 0 L 10 0
// Q 5 5 10 10 Z", whole numbers without a decimal point.
struct DumpedGlyph {
    std::int64_t advance = 0;
    std::int64_t leftSideBearing = 0;
    std::int64_t contours = 0;
    std::int64_t points = 0;
    std::string path;
};

// A GPOS ValueRecord's numbers, in font units.
struct DumpedValue {
    std::int64_t xPlacement = 0;
    std::int64_t yPlacement = 0;
    std::int64_t xAdvance = 0;
    std::int64_t yAdvance = 0;

    bool operator==(const DumpedValue&) const = default;
};

// A pair a lookup moves: the first glyph's adjustment and the second's.
struct DumpedPair {
    std::uint16_t left = 0;
    std::uint16_t right = 0;
    DumpedValue first;
    DumpedValue second;
};

// A lookup a script's kern feature runs, its type an extension's own; every pair it moves, sorted by left then right.
struct DumpedLookup {
    std::uint16_t type = 0;
    std::uint16_t flag = 0;
    std::uint16_t subtables = 0;
    std::vector<DumpedPair> pairs;
};

struct DumpedKernPair {
    std::uint16_t left = 0;
    std::uint16_t right = 0;
    std::int64_t value = 0;
};

// A kern table subtable: its coverage flags as the table's header layout keeps them, and a format 0 one's pairs.
struct DumpedKernSubtable {
    std::uint16_t coverage = 0;
    std::uint16_t format = 0;
    std::vector<DumpedKernPair> pairs;
};

// A contextual rule as fontTools reads it: format 1's glyphs or format 2's classes, the input past its first glyph, and
// each record's sequenceIndex and lookup.
struct DumpedContextRule {
    std::vector<std::uint16_t> backtrack;
    std::vector<std::uint16_t> laterInput;
    std::vector<std::uint16_t> lookahead;
    std::vector<std::pair<std::uint16_t, std::uint16_t>> records;
};

// A GSUB contextual subtable of format 1 or 2: its Coverage's glyphs in order, format 2's classes of the glyphs each
// ClassDef lists (a context subtable's one ClassDef as input's), and its rule sets by index, a null set holding none.
struct DumpedContextSubtable {
    std::uint16_t type = 0;
    std::uint16_t format = 0;
    std::vector<std::uint16_t> covered;
    std::map<std::uint16_t, std::uint16_t> backtrackClasses;
    std::map<std::uint16_t, std::uint16_t> inputClasses;
    std::map<std::uint16_t, std::uint16_t> lookaheadClasses;
    std::vector<std::vector<DumpedContextRule>> sets;
};

class FontDump {
public:
    // Lines "<table> <name> <value> [<name> <value>...]", values decimal or 0x hex; 'table "<tag>" ...' lines for
    // the directory; # comments. A line it cannot read throws, failing the test.
    explicit FontDump(std::string_view text);

    // The value of the line "<table> <field> ..."; throws when there is none, failing the test.
    std::int64_t number(std::string_view table, std::string_view field) const;
    bool has(std::string_view table, std::string_view field) const;
    const std::vector<DumpedTable>& tables() const;
    // Every cmap subtable, any format, in the file's order.
    const std::vector<DumpedSubtable>& cmapSubtables() const;
    // The characters the subtable of this platform and encoding maps.
    const std::vector<DumpedMapping>& cmapMappings(std::uint16_t platformID, std::uint16_t encodingID) const;
    // Every glyph, by glyph number.
    const std::vector<DumpedGlyph>& glyphs() const;
    // Each GPOS script's kern lookups, by script tag, in the order they run.
    const std::map<std::string, std::vector<std::uint16_t>, std::less<>>& kernScripts() const;
    // The lookups some script's kern feature runs, by lookup index.
    const std::map<std::uint16_t, DumpedLookup>& kernLookups() const;
    // GDEF's class of each glyph it lists.
    const std::map<std::uint16_t, std::uint16_t>& glyphClasses() const;
    // The kern table's subtables, in the file's order.
    const std::vector<DumpedKernSubtable>& kernSubtables() const;
    // Every GSUB lookup's contextual subtables, by lookup index and subtable index.
    const std::map<std::pair<std::uint16_t, std::uint16_t>, DumpedContextSubtable>& contextSubtables() const;

private:
    void parseCmapLine(const std::vector<std::string_view>& words);
    void parseGlyphLine(std::string_view line, const std::vector<std::string_view>& words);
    void parseKerningLine(std::string_view line, const std::vector<std::string_view>& words);
    void parseContextLine(std::string_view line, const std::vector<std::string_view>& words);
    DumpedGlyph& glyphAt(std::string_view number);

    std::map<std::string, std::int64_t, std::less<>> values;
    std::vector<DumpedTable> tableRecords;
    std::vector<DumpedSubtable> subtables;
    std::map<std::pair<std::uint16_t, std::uint16_t>, std::vector<DumpedMapping>> mappings;
    std::vector<DumpedGlyph> glyphRecords;
    std::map<std::string, std::vector<std::uint16_t>, std::less<>> scripts;
    std::map<std::uint16_t, DumpedLookup> lookups;
    std::map<std::uint16_t, std::uint16_t> classes;
    std::vector<DumpedKernSubtable> kernTableSubtables;
    std::map<std::pair<std::uint16_t, std::uint16_t>, DumpedContextSubtable> contexts;
};

// A font test's font and its dump, by name: "Ahem", "DejaVu Sans".
struct TestFont {
    std::string_view name;
    std::string_view fontPath;
    std::string_view dumpPath;
};

// The fonts tools/fetch_fonts.py downloads, and the dumps tests/CMakeLists.txt makes of them.
extern const TestFont ahem;
extern const TestFont dejaVuSans;

std::vector<std::uint8_t> readFontBytes(const TestFont& font);
FontDump readFontDump(const TestFont& font);

} // namespace test
