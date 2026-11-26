#include "font_builder.h"
#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/font.h"

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The small tables a font opens with, head, hhea, maxp and OS/2: every field against fontTools' dumps of real fonts,
// then each limit the spec sets, on fonts written by hand.

namespace {

using Fields = std::vector<std::pair<std::string_view, std::int64_t>>;

// Each field as "<name> <value>", so a failure names the field.
void checkFields(const test::FontDump& dump, std::string_view table, const Fields& fields) {
    for (const auto& [field, value] : fields) {
        CHECK_EQUAL(std::format("{} {} {}", table, field, value),
                    std::format("{} {} {}", table, field, dump.number(table, field)));
    }
}

void checkTablesAgainstDump(const test::TestFont& testFont) {
    const std::vector<std::uint8_t> bytes = test::readFontBytes(testFont);
    const test::FontDump dump = test::readFontDump(testFont);
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    const text::Head& head = font->head;
    checkFields(dump, "head",
                {{"unitsPerEm", head.unitsPerEm},
                 {"indexToLocFormat", head.indexToLocFormat},
                 {"xMin", head.xMin},
                 {"yMin", head.yMin},
                 {"xMax", head.xMax},
                 {"yMax", head.yMax},
                 {"macStyle", head.macStyle},
                 {"lowestRecPPEM", head.lowestRecPPEM}});
    const text::Hhea& hhea = font->hhea;
    checkFields(dump, "hhea",
                {{"ascender", hhea.ascender},
                 {"descender", hhea.descender},
                 {"lineGap", hhea.lineGap},
                 {"advanceWidthMax", hhea.advanceWidthMax},
                 {"numberOfHMetrics", hhea.numberOfHMetrics}});
    const text::Maxp& maxp = font->maxp;
    checkFields(dump, "maxp",
                {{"version", maxp.version},
                 {"numGlyphs", maxp.numGlyphs},
                 {"maxPoints", maxp.maxPoints},
                 {"maxContours", maxp.maxContours},
                 {"maxCompositePoints", maxp.maxCompositePoints},
                 {"maxCompositeContours", maxp.maxCompositeContours},
                 {"maxComponentDepth", maxp.maxComponentDepth}});
    REQUIRE(font->os2.has_value());
    const text::Os2& os2 = *font->os2;
    checkFields(dump, "OS/2",
                {{"version", os2.version},
                 {"usWeightClass", os2.usWeightClass},
                 {"usWidthClass", os2.usWidthClass},
                 {"fsSelection", os2.fsSelection},
                 {"sTypoAscender", os2.sTypoAscender},
                 {"sTypoDescender", os2.sTypoDescender},
                 {"sTypoLineGap", os2.sTypoLineGap},
                 {"usWinAscent", os2.usWinAscent},
                 {"usWinDescent", os2.usWinDescent}});
    // Ahem's OS/2 is version 3, DejaVu's version 1: the version 2 fields are there exactly when the dump has them.
    CHECK_EQUAL(os2.sxHeight.has_value(), dump.has("OS/2", "sxHeight"));
    CHECK_EQUAL(os2.sCapHeight.has_value(), dump.has("OS/2", "sCapHeight"));
    if (os2.sxHeight && os2.sCapHeight) {
        checkFields(dump, "OS/2", {{"sxHeight", *os2.sxHeight}, {"sCapHeight", *os2.sCapHeight}});
    }
}

std::string openResult(const std::vector<test::FontTable>& tables) {
    const auto bytes = test::fontFile(tables);
    const auto font = text::openFont(base::ByteView(bytes));
    return font ? "opened" : std::string(text::nameOf(font.error()));
}

std::string withHead(const test::HeadFields& fields) {
    return openResult(test::withTable(test::minimalFont(), test::headTable(fields)));
}

std::string withHhea(const test::HheaFields& fields) {
    return openResult(test::withTable(test::minimalFont(), test::hheaTable(fields)));
}

std::string withMaxp(const test::MaxpFields& fields) {
    return openResult(test::withTable(test::minimalFont(), test::maxpTable(fields)));
}

// The font with this OS/2 table, opened; it must open.
text::Font openWithOs2(const test::Os2Fields& fields, std::vector<std::uint8_t>& bytes) {
    bytes = test::fontFile(test::withTable(test::minimalFont(), test::os2Table(fields)));
    auto font = text::openFont(base::ByteView(bytes));
    if (!font) {
        throw std::runtime_error(std::format("did not open: {}", text::nameOf(font.error())));
    }
    return *font;
}

} // namespace

TEST(fontTablesAhem) {
    checkTablesAgainstDump(test::ahem);
}

TEST(fontTablesDejaVuSans) {
    checkTablesAgainstDump(test::dejaVuSans);
}

// The values the builder writes, read back: offsets the dumps' fonts could share by chance are told apart here.
TEST(fontTablesMinimalFont) {
    const auto bytes = test::fontFile(test::withTable(test::minimalFont(), test::os2Table()));
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    CHECK_EQUAL(font->head.unitsPerEm, 1000);
    CHECK_EQUAL(font->head.xMin, 10);
    CHECK_EQUAL(font->head.yMin, -200);
    CHECK_EQUAL(font->head.xMax, 510);
    CHECK_EQUAL(font->head.yMax, 800);
    CHECK_EQUAL(font->head.lowestRecPPEM, 3);
    CHECK_EQUAL(font->hhea.ascender, 810);
    CHECK_EQUAL(font->hhea.descender, -190);
    CHECK_EQUAL(font->hhea.lineGap, 33);
    CHECK_EQUAL(font->hhea.advanceWidthMax, 600);
    CHECK_EQUAL(font->hhea.numberOfHMetrics, 2);
    CHECK_EQUAL(font->maxp.numGlyphs, 2);
    CHECK_EQUAL(font->maxp.maxPoints, 3);
    CHECK_EQUAL(font->maxp.maxContours, 1);
    CHECK_EQUAL(font->maxp.maxComponentDepth, 1);
    REQUIRE(font->os2.has_value());
    CHECK_EQUAL(font->os2->usWeightClass, 500);
    CHECK_EQUAL(font->os2->fsSelection, 0x40);
    CHECK_EQUAL(font->os2->sTypoAscender, 780);
    CHECK_EQUAL(font->os2->sTypoDescender, -220);
    CHECK_EQUAL(font->os2->sTypoLineGap, 44);
    CHECK_EQUAL(font->os2->usWinAscent, 900);
    CHECK_EQUAL(font->os2->usWinDescent, 300);
    CHECK_EQUAL(font->os2->sxHeight.value_or(0), 480);
    CHECK_EQUAL(font->os2->sCapHeight.value_or(0), 690);
}

// The magic number, the 54 bytes, unitsPerEm "from 16 to 16384", indexToLocFormat 0 or 1.
TEST(fontHeadLimits) {
    CHECK_EQUAL(withHead({.magicNumber = 0x5F0F3CF4}), "BadHead");
    CHECK_EQUAL(withHead({.size = 53}), "BadHead");
    CHECK_EQUAL(withHead({.unitsPerEm = 15}), "BadHead");
    CHECK_EQUAL(withHead({.unitsPerEm = 16}), "opened");
    CHECK_EQUAL(withHead({.unitsPerEm = 16384}), "opened");
    CHECK_EQUAL(withHead({.unitsPerEm = 16385}), "BadHead");
    CHECK_EQUAL(withHead({.indexToLocFormat = 1}), "opened");
    CHECK_EQUAL(withHead({.indexToLocFormat = 2}), "BadHead");
    CHECK_EQUAL(withHead({.indexToLocFormat = -1}), "BadHead");
}

// Version 0.5 (CFF) is 6 bytes, 1.0 (TrueType) 32; no other version; glyph 0, .notdef, always exists.
TEST(fontMaxpLimits) {
    CHECK_EQUAL(withMaxp({.version = 0x00005000, .size = 6}), "opened");
    CHECK_EQUAL(withMaxp({.version = 0x00005000, .size = 5}), "BadMaxp");
    CHECK_EQUAL(withMaxp({.size = 31}), "BadMaxp");
    CHECK_EQUAL(withMaxp({.version = 0x00020000}), "BadMaxp");
    CHECK_EQUAL(withMaxp({.numGlyphs = 0}), "BadMaxp");
}

// A 0.5 table has no maxima: they read as zero.
TEST(fontMaxpVersionHalf) {
    const auto bytes = test::fontFile(test::withTable(test::minimalFont(), test::maxpTable({.version = 0x00005000})));
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    CHECK_EQUAL(font->maxp.numGlyphs, 2);
    CHECK_EQUAL(font->maxp.maxPoints, 0);
    CHECK_EQUAL(font->maxp.maxComponentDepth, 0);
}

// 36 bytes; numberOfHMetrics from 1 to numGlyphs, as hmtx holds that many advances and needs at least one.
TEST(fontHheaLimits) {
    CHECK_EQUAL(withHhea({.size = 35}), "BadHhea");
    CHECK_EQUAL(withHhea({.numberOfHMetrics = 0}), "BadHhea");
    CHECK_EQUAL(withHhea({.numberOfHMetrics = 1}), "opened");
    CHECK_EQUAL(withHhea({.numberOfHMetrics = 3}), "BadHhea");
}

// OS/2 is optional: a font without it opens.
TEST(fontOs2Missing) {
    const auto bytes = test::fontFile(test::minimalFont());
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    CHECK(!font->os2.has_value());
}

// Shorter than version 0's 78 bytes (old Apple fonts have 68): read as no OS/2, since hhea holds the metrics too.
TEST(fontOs2TooShort) {
    std::vector<std::uint8_t> bytes;
    CHECK(!openWithOs2({.version = 0, .size = 68}, bytes).os2.has_value());
    CHECK(!openWithOs2({.version = 0, .size = 77}, bytes).os2.has_value());
    CHECK(openWithOs2({.version = 0, .size = 78}, bytes).os2.has_value());
}

// sxHeight and sCapHeight came with version 2, whose table is 96 bytes: read only when both hold.
TEST(fontOs2VersionTwoFields) {
    std::vector<std::uint8_t> bytes;
    const text::Font versionOne = openWithOs2({.version = 1, .size = 86}, bytes);
    REQUIRE(versionOne.os2.has_value());
    CHECK(!versionOne.os2->sxHeight.has_value());
    CHECK(!versionOne.os2->sCapHeight.has_value());
    const text::Font shortVersionFour = openWithOs2({.version = 4, .size = 90}, bytes);
    REQUIRE(shortVersionFour.os2.has_value());
    CHECK(!shortVersionFour.os2->sxHeight.has_value());
    const text::Font versionOneLong = openWithOs2({.version = 1, .size = 96}, bytes);
    REQUIRE(versionOneLong.os2.has_value());
    CHECK(!versionOneLong.os2->sxHeight.has_value());
    const text::Font versionTwo = openWithOs2({.version = 2, .size = 96}, bytes);
    REQUIRE(versionTwo.os2.has_value());
    CHECK_EQUAL(versionTwo.os2->sxHeight.value_or(0), 480);
    CHECK_EQUAL(versionTwo.os2->sCapHeight.value_or(0), 690);
}
