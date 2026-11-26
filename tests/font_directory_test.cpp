#include "font_builder.h"
#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/font.h"
#include "text/table_directory.h"

#include <cstdint>
#include <string>
#include <vector>

// Opening a font file: its table directory and collections, checked against fontTools' dumps of real fonts, then
// broken files written by hand, each refused with its reason.

namespace {

// "opened", or the name of the error the file was refused with.
std::string openResult(const std::vector<std::uint8_t>& bytes, std::uint32_t index = 0) {
    const auto font = text::openFont(base::ByteView(bytes), index);
    return font ? "opened" : std::string(text::nameOf(font.error()));
}

// Each record as the dump has it, as one line, so a failure names the table.
void checkDirectoryAgainstDump(const test::TestFont& testFont) {
    const std::vector<std::uint8_t> bytes = test::readFontBytes(testFont);
    const test::FontDump dump = test::readFontDump(testFont);
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    const text::TableDirectory& directory = font->directory;
    CHECK_EQUAL(directory.sfntVersion, dump.number("sfnt", "version"));
    CHECK_EQUAL(directory.records.size(), dump.number("sfnt", "tables"));
    CHECK_EQUAL(directory.records.size(), dump.tables().size());
    for (const test::DumpedTable& expected : dump.tables()) {
        const std::string expectedLine =
            std::format("{} {:08X} {} {}", expected.tag, expected.checksum, expected.offset, expected.length);
        std::string actualLine = expected.tag + " missing";
        for (const text::TableRecord& record : directory.records) {
            if (text::tagName(record.tag) == expected.tag) {
                actualLine =
                    std::format("{} {:08X} {} {}", expected.tag, record.checksum, record.offset, record.length);
            }
        }
        CHECK_EQUAL(actualLine, expectedLine);
        const auto table = directory.find(text::tagOf(expected.tag));
        REQUIRE(table.has_value());
        CHECK_EQUAL(table->size(), expected.length);
    }
}

} // namespace

TEST(fontDirectoryAhem) {
    checkDirectoryAgainstDump(test::ahem);
}

TEST(fontDirectoryDejaVuSans) {
    checkDirectoryAgainstDump(test::dejaVuSans);
}

TEST(fontDirectoryMinimalFontOpens) {
    CHECK_EQUAL(openResult(test::fontFile(test::minimalFont())), "opened");
}

// A table the directory does not name is nothing.
TEST(fontDirectoryFindMissing) {
    const auto bytes = test::fontFile(test::minimalFont());
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    CHECK(!font->directory.find(text::tagOf("glyf")).has_value());
    CHECK(font->directory.find(text::tagOf("maxp")).has_value());
}

// TrueType outlines (0x00010000 and Apple's "true") and CFF ("OTTO") open; any other first four bytes are no font.
TEST(fontDirectoryVersions) {
    CHECK_EQUAL(openResult(test::fontFile(test::minimalFont(), text::tagOf("true"))), "opened");
    CHECK_EQUAL(openResult(test::fontFile(test::minimalFont(), text::tagOf("OTTO"))), "opened");
    CHECK_EQUAL(openResult(test::fontFile(test::minimalFont(), 0x00020000)), "UnknownFormat");
    CHECK_EQUAL(openResult(test::fontFile(test::minimalFont(), text::tagOf("wOFF"))), "UnknownFormat");
}

TEST(fontDirectoryTooShort) {
    CHECK_EQUAL(openResult({}), "TooShort");
    CHECK_EQUAL(openResult({0x00, 0x01, 0x00}), "TooShort");
    // The 12-byte header cut short.
    std::vector<std::uint8_t> bytes = test::fontFile(test::minimalFont());
    bytes.resize(11);
    CHECK_EQUAL(openResult(bytes), "TooShort");
    // Records promised past the end of the file.
    bytes = test::fontFile(test::minimalFont());
    bytes.resize(12 + 16 * 2);
    CHECK_EQUAL(openResult(bytes), "TooShort");
}

// At least one table, at most 4095 (OTS's limit).
TEST(fontDirectoryTableCount) {
    std::vector<std::uint8_t> bytes = test::fontFile(test::minimalFont());
    bytes[4] = 0;
    bytes[5] = 0;
    CHECK_EQUAL(openResult(bytes), "BadTableCount");
    bytes[4] = 0x10;
    CHECK_EQUAL(openResult(bytes), "BadTableCount");
}

// A table whose bytes leave the file, by its length or its offset, and by numbers that wrap around in 32 bits.
TEST(fontDirectoryTableOutsideFile) {
    const std::vector<std::uint8_t> good = test::fontFile(test::minimalFont());
    // The first record's offset and length, big-endian at 12 + 8 and 12 + 12.
    std::vector<std::uint8_t> bytes = good;
    bytes[12 + 12] = 0x01;
    CHECK_EQUAL(openResult(bytes), "TableOutsideFile");
    bytes = good;
    bytes[12 + 8] = 0x01;
    CHECK_EQUAL(openResult(bytes), "TableOutsideFile");
    bytes = good;
    for (int index = 8; index < 16; ++index) {
        bytes[12 + index] = 0xFF;
    }
    CHECK_EQUAL(openResult(bytes), "TableOutsideFile");
}

// The spec sorts records by tag; two of one tag are "unpredictable". Both refused, so a lookup can halve the search.
TEST(fontDirectoryOrder) {
    const auto unsorted = test::fontFile({test::maxpTable(), test::headTable(), test::hheaTable()});
    CHECK_EQUAL(openResult(unsorted), "BadDirectory");
    const auto twice = test::fontFile({test::headTable(), test::headTable(), test::hheaTable(), test::maxpTable()});
    CHECK_EQUAL(openResult(twice), "BadDirectory");
}

// Each table open needs is named.
TEST(fontDirectoryMissingTables) {
    for (const char* tag : {"head", "hhea", "maxp"}) {
        CHECK_EQUAL(openResult(test::fontFile(test::withoutTable(test::minimalFont(), tag))), "MissingTable");
    }
}

// A collection opens each of its fonts by index.
TEST(fontCollectionOpensEachFont) {
    const auto bytes = test::collectionFile({
        test::withTable(test::minimalFont(), test::headTable({.unitsPerEm = 1000})),
        test::withTable(test::minimalFont(), test::headTable({.unitsPerEm = 2048})),
    });
    const base::ByteView file(bytes);
    const auto count = text::fontCount(file);
    REQUIRE(count.has_value());
    CHECK_EQUAL(*count, 2u);
    const auto first = text::openFont(file, 0);
    const auto second = text::openFont(file, 1);
    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    CHECK_EQUAL(first->head.unitsPerEm, 1000);
    CHECK_EQUAL(second->head.unitsPerEm, 2048);
    CHECK_EQUAL(openResult(bytes, 2), "FontIndexOutOfRange");
}

// A plain font file holds one font: index 0.
TEST(fontCountOfOneFont) {
    const auto bytes = test::fontFile(test::minimalFont());
    const auto count = text::fontCount(base::ByteView(bytes));
    REQUIRE(count.has_value());
    CHECK_EQUAL(*count, 1u);
    CHECK_EQUAL(openResult(bytes, 1), "FontIndexOutOfRange");
    CHECK_EQUAL(text::nameOf(text::fontCount(base::ByteView(std::vector<std::uint8_t>{1, 2, 3, 4})).error()),
                "UnknownFormat");
}

// Whatever the bytes, opening answers and never throws (rule 9): every cut of Ahem, and Ahem with each of 4000
// bytes of its directory and small tables changed, by a fixed sequence so every run tries the same files.
TEST(fontOpenNeverThrows) {
    const std::vector<std::uint8_t> ahem = test::readFontBytes(test::ahem);
    int opened = 0;
    for (std::size_t size = 0; size <= ahem.size(); ++size) {
        const std::vector<std::uint8_t> cut(ahem.begin(), ahem.begin() + static_cast<std::ptrdiff_t>(size));
        opened += text::openFont(base::ByteView(cut)).has_value();
    }
    // Only cuts keeping every table whole open: from where the last table ends (padding may follow) to the full file.
    std::size_t tablesEnd = 0;
    for (const test::DumpedTable& table : test::readFontDump(test::ahem).tables()) {
        tablesEnd = std::max<std::size_t>(tablesEnd, std::size_t{table.offset} + table.length);
    }
    CHECK_EQUAL(opened, ahem.size() - tablesEnd + 1);
    // The directory (12 + 16 * 11 bytes), then head, hhea and maxp, where open reads.
    const std::vector<std::pair<std::size_t, std::size_t>> regions = {{0, 188}, {8416, 8508}, {10180, 10212}};
    std::uint32_t state = 12345;
    auto next = [&] {
        state = state * 1103515245u + 12345u;
        return state >> 8;
    };
    for (int trial = 0; trial < 4000; ++trial) {
        const auto& [start, end] = regions[trial % regions.size()];
        std::vector<std::uint8_t> changed = ahem;
        changed[start + next() % (end - start)] = static_cast<std::uint8_t>(next());
        (void)text::openFont(base::ByteView(changed));
    }
}

// No fonts, more than OTS's 65536, offsets past the end, a directory past the end, a collection inside a collection.
TEST(fontCollectionBroken) {
    const auto good = test::collectionFile({test::minimalFont(), test::minimalFont()});
    std::vector<std::uint8_t> bytes = good;
    bytes[11] = 0;
    CHECK_EQUAL(openResult(bytes), "BadCollection");
    bytes = good;
    bytes[9] = 0x01;
    bytes[10] = 0x00;
    bytes[11] = 0x01;
    CHECK_EQUAL(openResult(bytes), "BadCollection");
    bytes = good;
    bytes[10] = 0x10;
    bytes[11] = 0x00;
    CHECK_EQUAL(openResult(bytes, 0), "TooShort");
    bytes = good;
    // The second font's directory offset, at 12 + 4.
    bytes[12 + 4] = 0x7F;
    CHECK_EQUAL(openResult(bytes, 0), "opened");
    CHECK_EQUAL(openResult(bytes, 1), "TooShort");
    bytes = good;
    // The first directory's sfnt version, where the first offset points, made "ttcf".
    const std::size_t firstDirectory = 12 + 4 * 2;
    bytes[firstDirectory] = 't';
    bytes[firstDirectory + 1] = 't';
    bytes[firstDirectory + 2] = 'c';
    bytes[firstDirectory + 3] = 'f';
    CHECK_EQUAL(openResult(bytes, 0), "UnknownFormat");
    CHECK_EQUAL(openResult({'t', 't', 'c', 'f', 0, 1}), "TooShort");
}
