#include "file_names.h"
#include "font_builder.h"
#include "test.h"

#include "base/byte_view.h"
#include "platform/mapped_file.h"
#include "platform/system_fonts.h"
#include "text/coverage.h"
#include "text/font.h"
#include "text/glyph_digest.h"
#include "text/layout_table.h"
#include "text/lookup_plan.h"

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Coverage tables: each format's Coverage Indices, both sides of every range, each rule a broken table is refused by;
// the digest each one fills, checked over every system face's tables.

namespace {

std::string_view refusalOf(const std::vector<std::uint8_t>& bytes) {
    const auto coverage = text::Coverage::read(base::ByteView(bytes));
    return coverage ? "read" : text::nameOf(coverage.error());
}

std::optional<std::uint32_t> indexIn(const std::vector<std::uint8_t>& bytes, std::uint16_t glyph) {
    const auto coverage = text::Coverage::read(base::ByteView(bytes));
    REQUIRE(coverage.has_value());
    return coverage->indexOf(glyph);
}

text::GlyphDigest digestOf(const std::vector<std::uint8_t>& bytes) {
    const auto coverage = text::Coverage::read(base::ByteView(bytes));
    REQUIRE(coverage.has_value());
    text::GlyphDigest digest;
    coverage->addTo(digest);
    return digest;
}

// The lookup types whose every subtable format holds its Coverage at offset 2: GSUB's single, multiple, alternate
// and ligature, GPOS's single and pair.
bool coverageAtTwo(text::LayoutKind kind, std::uint16_t type) {
    return kind == text::LayoutKind::Gsub ? type >= 1 && type <= 4 : type == 1 || type == 2;
}

// A covered glyph the digest of its table says no to, in the first such subtable of the table's lookups; empty when
// none. Counts the tables checked into checked.
std::string falseNoIn(const text::LayoutTable& table, text::LayoutKind kind, std::uint16_t numGlyphs,
                      std::size_t& checked) {
    for (std::uint16_t index = 0; index < table.lookupCount(); ++index) {
        const auto lookup = table.lookup(index);
        if (!lookup || !coverageAtTwo(kind, lookup->type)) {
            continue;
        }
        for (const base::ByteView& subtable : lookup->subtables) {
            const auto bytes = text::subtableTableAt(subtable, 2);
            if (!bytes) {
                continue;
            }
            const auto coverage = text::Coverage::read(*bytes);
            if (!coverage) {
                continue;
            }
            text::GlyphDigest digest;
            coverage->addTo(digest);
            ++checked;
            for (std::uint16_t glyph = 0; glyph < numGlyphs; ++glyph) {
                if (coverage->indexOf(glyph) && !digest.mayHave(glyph)) {
                    return std::format("lookup {} glyph {}", index, glyph);
                }
            }
        }
    }
    return "";
}

} // namespace

// Format 1's glyphs each in the digest; a glyph told apart at shift 0 (8 against 7) out.
TEST(coverageFormat1FillsDigest) {
    const text::GlyphDigest digest = digestOf(test::coverageFormat1({3, 7, 20}));
    CHECK(digest.mayHave(3));
    CHECK(digest.mayHave(7));
    CHECK(digest.mayHave(20));
    CHECK(!digest.mayHave(8));
}

// Format 2's ranges, both ends of each, in the digest; the glyphs just past them out.
TEST(coverageFormat2FillsDigest) {
    const text::GlyphDigest digest = digestOf(test::coverageFormat2({
        {.startGlyph = 5, .endGlyph = 9, .value = 0},
        {.startGlyph = 100, .endGlyph = 102, .value = 5},
    }));
    for (std::uint16_t glyph : {5, 6, 9, 100, 102}) {
        CHECK(digest.mayHave(glyph));
    }
    CHECK(!digest.mayHave(4));
    CHECK(!digest.mayHave(10));
    CHECK(!digest.mayHave(103));
}

// Every Coverage table of every system face's GSUB and GPOS lookups that holds one at offset 2: each glyph it covers
// is one its digest may have.
TEST(coverageDigestNeverSaysNoInSystemFaces) {
    std::size_t checked = 0;
    std::vector<std::string> wrong;
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        const auto file = platform::MappedFile::open(face.path);
        REQUIRE(file.has_value());
        const auto font = text::openFont(base::ByteView(file->bytes()), face.faceIndex);
        REQUIRE(font.has_value());
        for (const text::LayoutKind kind : {text::LayoutKind::Gsub, text::LayoutKind::Gpos}) {
            const auto table = kind == text::LayoutKind::Gsub ? text::readGsub(*font) : text::readGpos(*font);
            if (!table) {
                continue;
            }
            const std::string falseNo = falseNoIn(*table, kind, font->maxp.numGlyphs, checked);
            if (!falseNo.empty()) {
                wrong.push_back(
                    std::format("{} face {}: {}", test::lowercaseFileName(face.path), face.faceIndex, falseNo));
            }
        }
    }
    CHECK(checked > 1000);
    CHECK_EQUAL(wrong.size(), 0u);
    for (std::size_t index = 0; index < wrong.size() && index < 10; ++index) {
        CHECK_EQUAL(wrong[index], "");
    }
}

// Format 1: a glyph's index is its place in the list; glyphs between, before and after are not covered.
TEST(coverageFormat1Indices) {
    const auto bytes = test::coverageFormat1({3, 7, 20});
    CHECK(indexIn(bytes, 3) == 0u);
    CHECK(indexIn(bytes, 7) == 1u);
    CHECK(indexIn(bytes, 20) == 2u);
    CHECK(indexIn(bytes, 0) == std::nullopt);
    CHECK(indexIn(bytes, 4) == std::nullopt);
    CHECK(indexIn(bytes, 21) == std::nullopt);
    CHECK(indexIn(bytes, 0xFFFF) == std::nullopt);
    CHECK_EQUAL(text::Coverage::read(base::ByteView(bytes))->size(), 3u);
}

// Format 2: a range's startCoverageIndex plus the distance into it; both ends of each range covered, the glyphs past
// them not.
TEST(coverageFormat2Indices) {
    const auto bytes = test::coverageFormat2({
        {.startGlyph = 5, .endGlyph = 9, .value = 0},
        {.startGlyph = 20, .endGlyph = 20, .value = 5},
        {.startGlyph = 100, .endGlyph = 102, .value = 6},
    });
    CHECK(indexIn(bytes, 5) == 0u);
    CHECK(indexIn(bytes, 9) == 4u);
    CHECK(indexIn(bytes, 20) == 5u);
    CHECK(indexIn(bytes, 101) == 7u);
    CHECK(indexIn(bytes, 102) == 8u);
    CHECK(indexIn(bytes, 4) == std::nullopt);
    CHECK(indexIn(bytes, 10) == std::nullopt);
    CHECK(indexIn(bytes, 19) == std::nullopt);
    CHECK(indexIn(bytes, 103) == std::nullopt);
    CHECK_EQUAL(text::Coverage::read(base::ByteView(bytes))->size(), 9u);
}

// The last glyph number, 65535, as an entry and as a range's end.
TEST(coverageReachesLastGlyph) {
    CHECK(indexIn(test::coverageFormat1({0, 0xFFFF}), 0xFFFF) == 1u);
    const auto ranges = test::coverageFormat2({{.startGlyph = 0xFFFE, .endGlyph = 0xFFFF, .value = 0}});
    CHECK(indexIn(ranges, 0xFFFF) == 1u);
    CHECK_EQUAL(text::Coverage::read(base::ByteView(ranges))->size(), 2u);
}

// No entries is a table covering nothing.
TEST(coverageEmpty) {
    CHECK(indexIn(test::coverageFormat1({}), 0) == std::nullopt);
    CHECK(indexIn(test::coverageFormat2({}), 0) == std::nullopt);
}

TEST(coverageRefusesUnknownFormat) {
    auto bytes = test::coverageFormat1({3});
    bytes[1] = 3;
    CHECK_EQUAL(refusalOf(bytes), "BadCoverage");
}

// Format 1's glyphs strictly increasing: one out of order or twice is refused.
TEST(coverageFormat1RefusesUnsorted) {
    CHECK_EQUAL(refusalOf(test::coverageFormat1({3, 7, 8})), "read");
    CHECK_EQUAL(refusalOf(test::coverageFormat1({3, 8, 7})), "BadCoverage");
    CHECK_EQUAL(refusalOf(test::coverageFormat1({3, 7, 7})), "BadCoverage");
}

// Format 2's ranges: each start at most its end, after the end before it, and its startCoverageIndex the count of
// glyphs before it.
TEST(coverageFormat2RefusesBrokenRanges) {
    const auto two = [](std::uint16_t secondStart, std::uint16_t secondEnd, std::uint16_t secondIndex) {
        return refusalOf(test::coverageFormat2({
            {.startGlyph = 5, .endGlyph = 9, .value = 0},
            {.startGlyph = secondStart, .endGlyph = secondEnd, .value = secondIndex},
        }));
    };
    CHECK_EQUAL(two(10, 10, 5), "read");
    CHECK_EQUAL(two(11, 10, 5), "BadCoverage");
    CHECK_EQUAL(two(9, 12, 5), "BadCoverage");
    CHECK_EQUAL(two(10, 12, 4), "BadCoverage");
    CHECK_EQUAL(two(10, 12, 6), "BadCoverage");
    CHECK_EQUAL(refusalOf(test::coverageFormat2({{.startGlyph = 5, .endGlyph = 9, .value = 1}})), "BadCoverage");
}

// Cut at every length short of whole, each format is refused, never read past its end.
TEST(coverageRefusesEveryCut) {
    const std::vector<std::vector<std::uint8_t>> tables = {
        test::coverageFormat1({3, 7, 20}),
        test::coverageFormat2(
            {{.startGlyph = 5, .endGlyph = 9, .value = 0}, {.startGlyph = 20, .endGlyph = 21, .value = 5}}),
    };
    for (const auto& table : tables) {
        for (std::size_t length = 0; length < table.size(); ++length) {
            CHECK_EQUAL(refusalOf({table.begin(), table.begin() + static_cast<std::ptrdiff_t>(length)}), "BadCoverage");
        }
        CHECK_EQUAL(refusalOf(table), "read");
    }
}
