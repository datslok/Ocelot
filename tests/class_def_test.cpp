#include "font_builder.h"
#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/class_def.h"
#include "text/font.h"
#include "text/glyph_classes.h"

#include <cstdint>
#include <format>
#include <stdexcept>
#include <string_view>
#include <vector>

// Class definitions: each format's classes on both sides of every range, each refusal; GDEF's glyph classes, every
// DejaVu Sans glyph against fontTools' dump.

namespace {

std::string_view refusalOf(const std::vector<std::uint8_t>& bytes) {
    const auto classDef = text::ClassDef::read(base::ByteView(bytes));
    return classDef ? "read" : text::nameOf(classDef.error());
}

std::uint16_t classIn(const std::vector<std::uint8_t>& bytes, std::uint16_t glyph) {
    const auto classDef = text::ClassDef::read(base::ByteView(bytes));
    REQUIRE(classDef.has_value());
    return classDef->classOf(glyph);
}

text::Font openedFont(const std::vector<std::uint8_t>& bytes) {
    const auto font = text::openFont(base::ByteView(bytes));
    if (!font) {
        throw std::runtime_error(std::format("font refused: {}", text::nameOf(font.error())));
    }
    return *font;
}

// The glyph's GDEF class in a minimal font holding this GDEF, or the error its classes were refused with.
std::string glyphClassIn(const test::FontTable& gdef, std::uint16_t glyph) {
    const auto bytes = test::fontFile(test::withTable(test::minimalFont(), gdef));
    const auto classes = text::readGlyphClasses(openedFont(bytes));
    return classes ? std::to_string(classes->classOf(glyph)) : std::string(text::nameOf(classes.error()));
}

} // namespace

// Format 1: one class a glyph from startGlyphID; glyphs before and past the array are class 0.
TEST(classDefFormat1Classes) {
    const auto bytes = test::classDefFormat1(10, {1, 0, 3});
    CHECK_EQUAL(classIn(bytes, 9), 0);
    CHECK_EQUAL(classIn(bytes, 10), 1);
    CHECK_EQUAL(classIn(bytes, 11), 0);
    CHECK_EQUAL(classIn(bytes, 12), 3);
    CHECK_EQUAL(classIn(bytes, 13), 0);
    CHECK_EQUAL(classIn(bytes, 0xFFFF), 0);
    CHECK_EQUAL(classIn(test::classDefFormat1(0xFFFF, {7}), 0xFFFF), 7);
    CHECK_EQUAL(classIn(test::classDefFormat1(10, {}), 10), 0);
}

// Format 2: a range's class from its start to its end; glyphs between ranges are class 0.
TEST(classDefFormat2Classes) {
    const auto bytes = test::classDefFormat2({
        {.startGlyph = 5, .endGlyph = 9, .value = 2},
        {.startGlyph = 20, .endGlyph = 30, .value = 1},
        {.startGlyph = 0xFFFF, .endGlyph = 0xFFFF, .value = 4},
    });
    CHECK_EQUAL(classIn(bytes, 4), 0);
    CHECK_EQUAL(classIn(bytes, 5), 2);
    CHECK_EQUAL(classIn(bytes, 9), 2);
    CHECK_EQUAL(classIn(bytes, 10), 0);
    CHECK_EQUAL(classIn(bytes, 19), 0);
    CHECK_EQUAL(classIn(bytes, 20), 1);
    CHECK_EQUAL(classIn(bytes, 30), 1);
    CHECK_EQUAL(classIn(bytes, 31), 0);
    CHECK_EQUAL(classIn(bytes, 0xFFFF), 4);
    CHECK_EQUAL(classIn(test::classDefFormat2({}), 0), 0);
}

// One made by default lists no glyph.
TEST(classDefDefaultIsAllZero) {
    const text::ClassDef none;
    CHECK_EQUAL(none.classOf(0), 0);
    CHECK_EQUAL(none.classOf(0xFFFF), 0);
}

TEST(classDefRefusesUnknownFormat) {
    auto bytes = test::classDefFormat1(10, {1});
    bytes[1] = 3;
    CHECK_EQUAL(refusalOf(bytes), "BadClassDef");
}

// Format 2's ranges: each start at most its end and after the end before it.
TEST(classDefFormat2RefusesBrokenRanges) {
    const auto two = [](std::uint16_t secondStart, std::uint16_t secondEnd) {
        return refusalOf(test::classDefFormat2({
            {.startGlyph = 5, .endGlyph = 9, .value = 1},
            {.startGlyph = secondStart, .endGlyph = secondEnd, .value = 2},
        }));
    };
    CHECK_EQUAL(two(10, 10), "read");
    CHECK_EQUAL(two(11, 10), "BadClassDef");
    CHECK_EQUAL(two(9, 12), "BadClassDef");
    CHECK_EQUAL(two(4, 4), "BadClassDef");
}

TEST(classDefRefusesEveryCut) {
    const std::vector<std::vector<std::uint8_t>> tables = {
        test::classDefFormat1(10, {1, 0, 3}),
        test::classDefFormat2(
            {{.startGlyph = 5, .endGlyph = 9, .value = 2}, {.startGlyph = 20, .endGlyph = 30, .value = 1}}),
    };
    for (const auto& table : tables) {
        for (std::size_t length = 0; length < table.size(); ++length) {
            CHECK_EQUAL(refusalOf({table.begin(), table.begin() + static_cast<std::ptrdiff_t>(length)}), "BadClassDef");
        }
        CHECK_EQUAL(refusalOf(table), "read");
    }
}

// GDEF's class definition read from the offset its header names.
TEST(glyphClassesFromGdef) {
    const auto gdef = test::gdefTable(test::classDefFormat1(1, {1, 3}));
    CHECK_EQUAL(glyphClassIn(gdef, 0), "0");
    CHECK_EQUAL(glyphClassIn(gdef, 1), "1");
    CHECK_EQUAL(glyphClassIn(gdef, 2), "3");
}

// No GDEF, or a GDEF whose offset is null: every glyph class 0.
TEST(glyphClassesWithoutGdef) {
    const auto bytes = test::fontFile(test::minimalFont());
    const auto classes = text::readGlyphClasses(openedFont(bytes));
    REQUIRE(classes.has_value());
    CHECK_EQUAL(classes->classOf(1), 0);
    CHECK_EQUAL(glyphClassIn(test::gdefTable({}), 1), "0");
}

// A header cut short of version 1.0's 12 bytes, a major version but 1, or a class definition past the table.
TEST(glyphClassesRefusals) {
    auto cut = test::gdefTable({});
    cut.bytes.resize(11);
    CHECK_EQUAL(glyphClassIn(cut, 1), "BadGdef");
    CHECK_EQUAL(glyphClassIn(test::gdefTable(test::classDefFormat1(1, {1}), 2), 1), "BadGdef");
    auto past = test::gdefTable(test::classDefFormat1(1, {1}));
    past.bytes.resize(13);
    CHECK_EQUAL(glyphClassIn(past, 1), "BadClassDef");
    auto offsetPastEnd = test::gdefTable({});
    offsetPastEnd.bytes[5] = 40;
    CHECK_EQUAL(glyphClassIn(offsetPastEnd, 1), "BadClassDef");
}

// Every DejaVu Sans glyph's class matches fontTools'; glyphs GDEF does not list are 0.
TEST(glyphClassesDejaVuSansEveryGlyph) {
    const auto bytes = test::readFontBytes(test::dejaVuSans);
    const text::Font font = openedFont(bytes);
    const auto classes = text::readGlyphClasses(font);
    REQUIRE(classes.has_value());
    const test::FontDump dump = test::readFontDump(test::dejaVuSans);
    const auto& dumped = dump.glyphClasses();
    std::size_t listed = 0;
    for (std::uint32_t glyph = 0; glyph < font.maxp.numGlyphs; ++glyph) {
        const auto found = dumped.find(static_cast<std::uint16_t>(glyph));
        const std::uint16_t expected = found == dumped.end() ? 0 : found->second;
        listed += expected != 0;
        CHECK_EQUAL(classes->classOf(static_cast<std::uint16_t>(glyph)), expected);
    }
    CHECK_EQUAL(listed, 6250u);
}
