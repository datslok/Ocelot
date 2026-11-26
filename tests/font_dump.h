#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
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

class FontDump {
public:
    // Lines "<table> <name> <value> [<name> <value>...]", values decimal or 0x hex; 'table "<tag>" ...' lines for
    // the directory; # comments. A line it cannot read throws, failing the test.
    explicit FontDump(std::string_view text);

    // The value of the line "<table> <field> ..."; throws when there is none, failing the test.
    std::int64_t number(std::string_view table, std::string_view field) const;
    bool has(std::string_view table, std::string_view field) const;
    const std::vector<DumpedTable>& tables() const;

private:
    std::map<std::string, std::int64_t, std::less<>> values;
    std::vector<DumpedTable> tableRecords;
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
