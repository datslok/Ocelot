#include "font_builder.h"
#include "opened_font.h"
#include "shaper_comparison.h"
#include "test.h"

#include "text/layout_table.h"
#include "text/shaper.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

// Marks as HarfBuzz treats them (hb_ot_position_plan in hb-ot-shape.cc): classes from GDEF, else from
// General_Category; their advances zeroed after kerning, a font without GPOS keeping them where they were drawn;
// kerning skipping them. On fonts written by hand, each checked against HarfBuzz.

namespace {

using test::differenceFromHarfBuzz;
using test::Offsets;
using test::shaped;

// Glyph 1 is A, 2 is B, 3 is U+0301 COMBINING ACUTE ACCENT (Mn), 4 is U+034F COMBINING GRAPHEME JOINER (Mn and
// default-ignorable); each glyph's advance is 100 plus its number.
constexpr std::uint16_t letterA = 1;
constexpr std::uint16_t letterB = 2;
constexpr std::uint16_t acute = 3;
constexpr std::uint16_t graphemeJoiner = 4;

struct MarkFontTables {
    std::optional<test::FontTable> gdef = std::nullopt;
    std::optional<test::FontTable> gpos = std::nullopt;
    std::optional<test::FontTable> kern = std::nullopt;
};

test::OpenedFont markFont(const MarkFontTables& extra) {
    auto tables = test::fontWithGlyphs({{}, {}, {}, {}, {}});
    tables = test::withTable(tables, test::cmapTable({{.subtable = test::format4Subtable({
                                                           {.startCode = 0x41, .endCode = 0x42, .idDelta = 1 - 0x41},
                                                           {.startCode = 0x301, .endCode = 0x301, .idDelta = 3 - 0x301},
                                                           {.startCode = 0x34F, .endCode = 0x34F, .idDelta = 4 - 0x34F},
                                                           {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                                       })}}));
    for (const auto& table : {extra.gdef, extra.gpos, extra.kern}) {
        if (table) {
            tables = test::withTable(tables, *table);
        }
    }
    return test::OpenedFont(test::fontFile(tables));
}

// A GPOS whose one kern pair, the grapheme joiner before itself, no text here has: the font has GPOS, nothing more.
test::FontTable unusedGpos() {
    const std::vector<std::uint8_t> pairs =
        test::pairPosFormat1(0x0004, 0, test::coverageFormat1({graphemeJoiner}),
                             {{{.secondGlyph = graphemeJoiner, .first = {.xAdvance = -1}}}});
    return test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}}, {{.tag = "kern", .lookups = {0}}},
                             {{.type = 2, .subtables = {pairs}}});
}

// GDEF making B a mark and the acute a base glyph, against their General_Category.
test::FontTable gdefSwappingClasses() {
    return test::gdefTable({.glyphClassDef = test::classDefFormat1(letterB, {3, 1})});
}

// A kern table of one format 0 subtable of this one pair.
test::FontTable kernPair(std::uint16_t left, std::uint16_t right, std::int16_t value, std::uint8_t coverage = 0x01) {
    return test::kernTable({{.coverage = coverage, .pairs = {{.left = left, .right = right, .value = value}}}});
}

// A format 1 subtable (Apple's state machine, KerxSubTableFormat1 of ObsoleteTypes in HarfBuzz) that does nothing:
// 4 classes (the least HarfBuzz takes), no glyph classed, two states each of entry 0, which keeps state 0 and has no
// action. Offsets from its state table's start: the header and kernAction (10 bytes), the class table at 10, the
// states at 14, the entry at 22, kernAction pointing past it.
std::vector<std::uint8_t> idleStateMachine() {
    return {
        0, 4,  0, 10, 0, 14, 0, 22, 0, 26, // nClasses, classTable, stateArray, entryTable, kernAction
        0, 1,  0, 0,                       // firstGlyph 1, no glyph
        0, 0,  0, 0,  0, 0,  0, 0,         // states 0 and 1, every class entry 0
        0, 14, 0, 0,                       // newState: the state array's offset (state 0), flags 0
    };
}

} // namespace

// Without GDEF, U+0301 is a mark by General_Category: no advance, its offset back by the advance it had so it stays
// where it was drawn, as the font has no GPOS to place it.
TEST(markZeroedByGeneralCategory) {
    const test::OpenedFont font = markFont({});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"A\u0301"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = acute, .cluster = 0, .xAdvance = 0, .xOffset = -103}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, u"A\u0301", Offsets::Skipped), "");
}

// With GPOS, which places marks, a mark zeroed keeps its offset.
TEST(markZeroedBesideGposKeepsOffset) {
    const test::OpenedFont font = markFont({.gpos = unusedGpos()});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"A\u0301"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = acute, .cluster = 0, .xAdvance = 0}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, u"A\u0301"), "");
}

// GDEF's classes win over General_Category: B a mark, zeroed; the acute a base glyph, keeping its advance.
TEST(markClassesFromGdef) {
    const test::OpenedFont font = markFont({.gdef = gdefSwappingClasses(), .gpos = unusedGpos()});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB\u0301"));
    REQUIRE(glyphs.size() == 3);
    CHECK_EQUAL(glyphs[1].xAdvance, 0);
    CHECK_EQUAL(glyphs[2].xAdvance, 103);
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, u"AB\u0301"), "");
}

// The kern table's pass skips marks between a pair: A and B kern across the acute, HarfBuzz's split of -40.
TEST(markSkippedByKernTable) {
    const test::OpenedFont font = markFont({.kern = kernPair(letterA, letterB, -40)});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"A\u0301B"));
    REQUIRE(glyphs.size() == 3);
    CHECK_EQUAL(glyphs[0].xAdvance, 101 - 20);
    CHECK_EQUAL(glyphs[2].xAdvance, 102 - 20);
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, u"A\u0301B", Offsets::Skipped), "");
}

// ...but a mark starts a pair all the same (hb_kern_machine_t checks only the second glyph): the acute kerns with B.
TEST(markStartsKernTablePair) {
    const test::OpenedFont font = markFont({.kern = kernPair(acute, letterB, -40)});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"\u0301B"));
    REQUIRE(glyphs.size() == 2);
    CHECK_EQUAL(glyphs[1].xAdvance, 102 - 20);
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, u"\u0301B", Offsets::Skipped), "");
}

// The grapheme joiner, Mn but default-ignorable, is never a mark (hb_synthesize_glyph_classes): a GPOS lookup that
// ignores marks still starts its pair with B there, B's advance shortened by 30.
TEST(markNeverDefaultIgnorable) {
    const std::vector<std::uint8_t> pairs = test::pairPosFormat1(
        0, 0x0004, test::coverageFormat1({graphemeJoiner}), {{{.secondGlyph = letterB, .second = {.xAdvance = -30}}}});
    const auto gpos = test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}}, {{.tag = "kern", .lookups = {0}}},
                                        {{.type = 2, .flag = text::lookupFlag::ignoreMarks, .subtables = {pairs}}});
    const test::OpenedFont font = markFont({.gpos = gpos});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"\u034FB"));
    // The font has no space glyph to draw the joiner as, so it is left out.
    REQUIRE(glyphs.size() == 1);
    CHECK_EQUAL(glyphs[0].xAdvance, 102 - 30);
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, u"\u034FB"), "");
}

// A kern table with a state machine keeps marks' advances (zero_marks in hb_ot_shape_planner_t::compile): B, a mark
// by GDEF, keeps its 102.
TEST(markKeptBesideKernStateMachine) {
    const auto kern = test::kernTable({{.format = 1, .otherFormat = idleStateMachine()},
                                       {.pairs = {{.left = letterA, .right = acute, .value = -10}}}});
    const test::OpenedFont font = markFont({.gdef = gdefSwappingClasses(), .kern = kern});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    REQUIRE(glyphs.size() == 2);
    CHECK_EQUAL(glyphs[1].xAdvance, 102);
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, u"AB", Offsets::Skipped), "");
}

// A kern table with a cross-stream subtable keeps a zeroed mark's offset (adjust_mark_positioning_when_zeroing), and
// HarfBuzz places no mark by its fallback then, so offsets compare.
TEST(markKeepsOffsetBesideCrossStreamKerning) {
    const test::OpenedFont font = markFont({.gdef = gdefSwappingClasses(), .kern = kernPair(acute, acute, 5, 0x05)});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = letterB, .cluster = 1, .xAdvance = 0}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, u"AB"), "");
}
