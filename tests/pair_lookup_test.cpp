#include "font_builder.h"
#include "font_dump.h"
#include "gsub_font.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/font.h"
#include "text/layout_table.h"
#include "text/pair_lookup.h"

#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Pair adjustment lookups: every pair DejaVu Sans's kern lookups move against fontTools' dump; then each format, the
// first matching subtable deciding, extensions, and each refusal, on subtables written by hand.

namespace {

constexpr std::uint16_t xAdvance = 0x0004;

text::ValueRecord valueOf(const test::DumpedValue& dumped) {
    return {
        .xPlacement = static_cast<std::int32_t>(dumped.xPlacement),
        .yPlacement = static_cast<std::int32_t>(dumped.yPlacement),
        .xAdvance = static_cast<std::int32_t>(dumped.xAdvance),
        .yAdvance = static_cast<std::int32_t>(dumped.yAdvance),
    };
}

text::ValueRecord advance(std::int32_t xAdvanceValue) {
    return {.xAdvance = xAdvanceValue};
}

// A lookup of type 2 holding these subtables, each viewed from its own bytes.
text::Lookup lookupOf(const std::vector<std::vector<std::uint8_t>>& subtables, std::uint16_t flag = 0) {
    text::Lookup lookup{.type = 2, .flag = flag, .subtables = {}};
    for (const auto& bytes : subtables) {
        lookup.subtables.push_back(base::ByteView(bytes));
    }
    return lookup;
}

text::PairLookup readLookup(const std::vector<std::vector<std::uint8_t>>& subtables) {
    const auto lookup = text::PairLookup::read(lookupOf(subtables));
    REQUIRE(lookup.has_value());
    return *lookup;
}

std::string_view refusalOf(const std::vector<std::uint8_t>& subtable) {
    const auto lookup = text::PairLookup::read(lookupOf({subtable}));
    return lookup ? "read" : text::nameOf(lookup.error());
}

// What the lookup does to the pair's x advances, or nothing; the value tests check the other fields.
std::optional<std::int32_t> kernOf(const text::PairLookup& lookup, std::uint16_t left, std::uint16_t right) {
    const auto adjustment = lookup.adjustment(left, right);
    if (!adjustment) {
        return std::nullopt;
    }
    return adjustment->first.xAdvance;
}

// Two classes of first glyph (1: glyphs 1 and 2; 0 the rest) by three of second (1: glyph 3, 2: glyphs 4 and 5),
// covering glyphs 1 to 2 and 7: cell (row, column) kerns by -(10 * row + column) - 1.
test::PairPosFormat2 classPairs() {
    test::PairPosFormat2 fields{
        .coverage = test::coverageFormat1({1, 2, 7}),
        .classDef1 = test::classDefFormat2({{.startGlyph = 1, .endGlyph = 2, .value = 1}}),
        .classDef2 = test::classDefFormat1(3, {1, 2, 2}),
        .class1Count = 2,
        .class2Count = 3,
    };
    for (std::int16_t row = 0; row < 2; ++row) {
        for (std::int16_t column = 0; column < 3; ++column) {
            fields.matrix.push_back(
                {test::PairValue{.xAdvance = static_cast<std::int16_t>(-(10 * row + column) - 1)}, test::PairValue{}});
        }
    }
    return fields;
}

} // namespace

// Each DejaVu Sans kern lookup (both format 2) moves every pair the dump lists by the dump's values and no other. All
// pairs would be 39 million a lookup; these reach every pair the dump lists or could have left out: each left glyph
// the dump names with every right glyph, and every left glyph with each right glyph the dump names.
TEST(pairLookupDejaVuSansEveryPair) {
    const std::vector<std::uint8_t> bytes = test::readFontBytes(test::dejaVuSans);
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    const auto gpos = text::readGpos(*font);
    REQUIRE(gpos.has_value());
    const test::FontDump dump = test::readFontDump(test::dejaVuSans);
    const std::uint16_t glyphCount = font->maxp.numGlyphs;
    for (const auto& [index, dumped] : dump.kernLookups()) {
        const auto lookupTable = gpos->lookup(index);
        REQUIRE(lookupTable.has_value());
        const auto lookup = text::PairLookup::read(*lookupTable);
        REQUIRE(lookup.has_value());
        std::map<std::pair<std::uint16_t, std::uint16_t>, text::PairAdjustment> expected;
        std::set<std::uint16_t> lefts;
        std::set<std::uint16_t> rights;
        for (const test::DumpedPair& pair : dumped.pairs) {
            expected[{pair.left, pair.right}] = {.first = valueOf(pair.first), .second = valueOf(pair.second)};
            lefts.insert(pair.left);
            rights.insert(pair.right);
        }
        std::size_t wrong = 0;
        std::string firstWrong;
        const auto compare = [&](std::uint16_t left, std::uint16_t right) {
            const auto found = expected.find({left, right});
            const text::PairAdjustment want = found == expected.end() ? text::PairAdjustment{} : found->second;
            const text::PairAdjustment got = lookup->adjustment(left, right).value_or(text::PairAdjustment{});
            if (got.first != want.first || got.second != want.second) {
                if (wrong++ == 0) {
                    firstWrong = std::format("lookup {} pair {} {}: x advance {} not {}", index, left, right,
                                             got.first.xAdvance, want.first.xAdvance);
                }
            }
        };
        for (std::uint16_t left : lefts) {
            for (std::uint32_t right = 0; right < glyphCount; ++right) {
                compare(left, static_cast<std::uint16_t>(right));
            }
        }
        for (std::uint32_t left = 0; left < glyphCount; ++left) {
            for (std::uint16_t right : rights) {
                compare(static_cast<std::uint16_t>(left), right);
            }
        }
        CHECK_EQUAL(firstWrong, std::string());
        CHECK_EQUAL(wrong, 0u);
        CHECK_EQUAL(lookup->flag(), dumped.flag);
    }
}

// Format 1: a covered first glyph's PairSet lists its second glyphs, each found by binary search; a second glyph it
// does not list, or a first glyph not covered, is no match.
TEST(pairLookupFormat1Pairs) {
    const text::PairLookup lookup = readLookup({test::pairPosFormat1(
        xAdvance, 0, test::coverageFormat1({3, 8}),
        {
            {{.secondGlyph = 2, .first = {.xAdvance = -20}}, {.secondGlyph = 5, .first = {.xAdvance = -50}}},
            {{.secondGlyph = 1, .first = {.xAdvance = 30}},
             {.secondGlyph = 3, .first = {.xAdvance = 0}},
             {.secondGlyph = 9, .first = {.xAdvance = -90}}},
        })});
    CHECK(kernOf(lookup, 3, 2) == -20);
    CHECK(kernOf(lookup, 3, 5) == -50);
    CHECK(kernOf(lookup, 8, 1) == 30);
    CHECK(kernOf(lookup, 8, 3) == 0);
    CHECK(kernOf(lookup, 8, 9) == -90);
    for (std::uint16_t right : {0, 1, 3, 4, 6, 9}) {
        CHECK(kernOf(lookup, 3, right) == std::nullopt);
    }
    for (std::uint16_t right : {0, 2, 4, 8, 10}) {
        CHECK(kernOf(lookup, 8, right) == std::nullopt);
    }
    CHECK(kernOf(lookup, 5, 2) == std::nullopt);
    CHECK(kernOf(lookup, 2, 2) == std::nullopt);
}

// Format 2: a covered first glyph matches every second glyph, unlisted glyphs being class 0 on either side; a first
// glyph not covered does not, whatever its class.
TEST(pairLookupFormat2Classes) {
    const text::PairLookup lookup = readLookup({test::pairPosFormat2(classPairs())});
    CHECK(kernOf(lookup, 1, 3) == -12);
    CHECK(kernOf(lookup, 2, 4) == -13);
    CHECK(kernOf(lookup, 2, 5) == -13);
    CHECK(kernOf(lookup, 1, 0) == -11);
    CHECK(kernOf(lookup, 1, 6) == -11);
    CHECK(kernOf(lookup, 7, 3) == -2);
    CHECK(kernOf(lookup, 7, 5) == -3);
    CHECK(kernOf(lookup, 7, 7) == -1);
    CHECK(kernOf(lookup, 3, 3) == std::nullopt);
    CHECK(kernOf(lookup, 0, 3) == std::nullopt);
}

// Every field of both values, device offsets skipped between them; the second glyph positioned whenever valueFormat2
// names a field, even one of zero.
TEST(pairLookupValueFormats) {
    const test::PairValue first{.xPlacement = 1, .yPlacement = -2, .xAdvance = 3, .yAdvance = -4};
    const test::PairValue second{.xPlacement = -5, .yPlacement = 6, .xAdvance = -7, .yAdvance = 8};
    const auto both = readLookup({test::pairPosFormat1(0x00FF, 0x00FF, test::coverageFormat1({1}),
                                                       {{{.secondGlyph = 2, .first = first, .second = second}}})})
                          .adjustment(1, 2);
    REQUIRE(both.has_value());
    CHECK(both->first == (text::ValueRecord{.xPlacement = 1, .yPlacement = -2, .xAdvance = 3, .yAdvance = -4}));
    CHECK(both->second == (text::ValueRecord{.xPlacement = -5, .yPlacement = 6, .xAdvance = -7, .yAdvance = 8}));
    CHECK(both->positionsSecond);
    // y advance and x placement only, each side; then nothing on the second side.
    const auto some = readLookup({test::pairPosFormat1(0x0009, 0x0001, test::coverageFormat1({1}),
                                                       {{{.secondGlyph = 2, .first = first, .second = {}}}})})
                          .adjustment(1, 2);
    REQUIRE(some.has_value());
    CHECK(some->first == (text::ValueRecord{.xPlacement = 1, .yAdvance = -4}));
    CHECK(some->second == text::ValueRecord{});
    CHECK(some->positionsSecond);
    const auto firstOnly =
        readLookup({test::pairPosFormat2({.coverage = test::coverageFormat1({1}),
                                          .classDef1 = test::classDefFormat1(0, {}),
                                          .classDef2 = test::classDefFormat1(0, {}),
                                          .class1Count = 1,
                                          .class2Count = 1,
                                          .matrix = {{test::PairValue{.xAdvance = -60}, test::PairValue{}}}})})
            .adjustment(1, 2);
    REQUIRE(firstOnly.has_value());
    CHECK(*firstOnly == (text::PairAdjustment{.first = advance(-60), .second = {}, .positionsSecond = false}));
}

// The first subtable matching a pair decides, even with a value of 0: format 1 passes a second glyph its PairSet does
// not list, format 2 a class past its matrix, to the next subtable.
TEST(pairLookupFirstMatchingSubtableWins) {
    auto pastMatrix = classPairs();
    pastMatrix.classDef2 = test::classDefFormat1(3, {1, 2, 3});
    const text::PairLookup lookup = readLookup({
        test::pairPosFormat1(xAdvance, 0, test::coverageFormat1({1}),
                             {{{.secondGlyph = 3, .first = {.xAdvance = 0}}, {.secondGlyph = 6}}}),
        test::pairPosFormat2(pastMatrix),
        test::pairPosFormat1(
            xAdvance, 0, test::coverageFormat1({1, 2}),
            {{{.secondGlyph = 4, .first = {.xAdvance = -99}}}, {{.secondGlyph = 5, .first = {.xAdvance = -77}}}}),
    });
    CHECK(kernOf(lookup, 1, 3) == 0);
    CHECK(kernOf(lookup, 1, 6) == 0);
    CHECK(kernOf(lookup, 1, 4) == -13);
    CHECK(kernOf(lookup, 1, 0) == -11);
    CHECK(kernOf(lookup, 1, 5) == std::nullopt);
    CHECK(kernOf(lookup, 2, 5) == -77);
    CHECK(kernOf(lookup, 2, 4) == -13);
}

// A lookup's digest joins its subtables': it may start a pair at glyph 1 or 2, the two subtables', not at 3; it may
// apply in a run holding either, not in one of 3s or an empty one.
TEST(pairLookupDigest) {
    const text::PairLookup lookup = readLookup({
        test::pairPosFormat1(xAdvance, 0, test::coverageFormat1({1}), {{{.secondGlyph = 3}}}),
        test::pairPosFormat1(xAdvance, 0, test::coverageFormat1({2}), {{{.secondGlyph = 3}}}),
    });
    CHECK(lookup.mayStartAt(1));
    CHECK(lookup.mayStartAt(2));
    CHECK(!lookup.mayStartAt(3));
    CHECK(lookup.mayApplyIn(test::digestOf({3, 1})));
    CHECK(lookup.mayApplyIn(test::digestOf({2})));
    CHECK(!lookup.mayApplyIn(test::digestOf({3})));
    CHECK(!lookup.mayApplyIn(test::digestOf({})));
}

// An extension lookup reads as the pair lookup it points to.
TEST(pairLookupBehindExtension) {
    const auto subtable = test::pairPosFormat1(xAdvance, 0, test::coverageFormat1({1}),
                                               {{{.secondGlyph = 2, .first = {.xAdvance = -40}}}});
    const test::FontTable table =
        test::layoutTable({}, {}, {{.type = 9, .subtables = {test::extensionSubtable(2, subtable)}}});
    const auto gpos = text::LayoutTable::read(base::ByteView(table.bytes), 9);
    REQUIRE(gpos.has_value());
    const auto lookupTable = gpos->lookup(0);
    REQUIRE(lookupTable.has_value());
    const auto lookup = text::PairLookup::read(*lookupTable);
    REQUIRE(lookup.has_value());
    CHECK(kernOf(*lookup, 1, 2) == -40);
}

// A lookup of another type is the caller's bug; one of no subtables matches nothing.
TEST(pairLookupTypes) {
    bool threw = false;
    try {
        static_cast<void>(text::PairLookup::read(text::Lookup{.type = 8, .subtables = {}}));
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(kernOf(readLookup({}), 1, 2) == std::nullopt);
}

// Each rule a pair subtable is refused by, and the lookup with it: an unknown format; value format bits the spec
// reserves; a null Coverage or ClassDef offset, which the spec does not allow; Coverage or ClassDef broken; format 1
// with a PairSet for each covered glyph but fewer or more, a PairSet's second glyphs out of order or repeated, or cut
// short; format 2's matrix cut short.
TEST(pairLookupRefusals) {
    const auto pairs = [](std::vector<test::PairRecord> records) {
        return test::pairPosFormat1(xAdvance, 0, test::coverageFormat1({1}), {records});
    };
    CHECK_EQUAL(refusalOf(pairs({{.secondGlyph = 2}, {.secondGlyph = 3}})), "read");
    auto format3 = pairs({});
    format3[1] = 3;
    CHECK_EQUAL(refusalOf(format3), "BadLookup");
    CHECK_EQUAL(refusalOf(test::pairPosFormat1(0x0104, 0, test::coverageFormat1({1}), {{}})), "BadLookup");
    CHECK_EQUAL(refusalOf(test::pairPosFormat1(xAdvance, 0x8000, test::coverageFormat1({1}), {{}})), "BadLookup");
    auto nullCoverage = pairs({});
    nullCoverage[2] = 0;
    nullCoverage[3] = 0;
    CHECK_EQUAL(refusalOf(nullCoverage), "BadLookup");
    CHECK_EQUAL(refusalOf(test::pairPosFormat1(xAdvance, 0, test::coverageFormat1({2, 1}), {{}, {}})), "BadCoverage");
    CHECK_EQUAL(refusalOf(test::pairPosFormat1(xAdvance, 0, test::coverageFormat1({1, 2}), {{}})), "BadLookup");
    CHECK_EQUAL(refusalOf(test::pairPosFormat1(xAdvance, 0, test::coverageFormat1({1}), {{}, {}})), "BadLookup");
    CHECK_EQUAL(refusalOf(pairs({{.secondGlyph = 3}, {.secondGlyph = 2}})), "BadLookup");
    CHECK_EQUAL(refusalOf(pairs({{.secondGlyph = 2}, {.secondGlyph = 2}})), "BadLookup");
    auto pairSetCut = pairs({{.secondGlyph = 2}, {.secondGlyph = 3}});
    pairSetCut.resize(pairSetCut.size() - 1);
    CHECK_EQUAL(refusalOf(pairSetCut), "BadLookup");

    CHECK_EQUAL(refusalOf(test::pairPosFormat2(classPairs())), "read");
    for (std::size_t field : {8u, 10u}) {
        auto nullClassDef = test::pairPosFormat2(classPairs());
        nullClassDef[field] = 0;
        nullClassDef[field + 1] = 0;
        CHECK_EQUAL(refusalOf(nullClassDef), "BadLookup");
    }
    auto badClassDef = classPairs();
    badClassDef.classDef2 = test::classDefFormat2({{.startGlyph = 5, .endGlyph = 4, .value = 1}});
    CHECK_EQUAL(refusalOf(test::pairPosFormat2(badClassDef)), "BadClassDef");
    // class1Count 256: the matrix runs past the subtable's end, its Coverage and ClassDefs still inside.
    auto matrixPastEnd = test::pairPosFormat2(classPairs());
    matrixPastEnd[12] = 1;
    matrixPastEnd[13] = 0;
    CHECK_EQUAL(refusalOf(matrixPastEnd), "BadLookup");
}

// Cut at every length, each format's subtable is read or refused, and every pair of one that reads is answered:
// nothing throws.
TEST(pairLookupEveryCutNeverThrows) {
    const std::vector<std::vector<std::uint8_t>> wholes = {
        test::pairPosFormat1(0x00FF, 0x0005, test::coverageFormat2({{.startGlyph = 1, .endGlyph = 2, .value = 0}}),
                             {{{.secondGlyph = 2}, {.secondGlyph = 4}}, {{.secondGlyph = 1}}}),
        test::pairPosFormat2(classPairs()),
    };
    for (const auto& whole : wholes) {
        std::size_t read = 0;
        for (std::size_t length = 0; length <= whole.size(); ++length) {
            const std::vector<std::uint8_t> cut(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(length));
            const auto lookup = text::PairLookup::read(lookupOf({cut}));
            if (!lookup) {
                continue;
            }
            ++read;
            for (std::uint16_t left = 0; left < 10; ++left) {
                for (std::uint16_t right = 0; right < 10; ++right) {
                    static_cast<void>(lookup->adjustment(left, right));
                }
            }
        }
        CHECK_EQUAL(read, 1u);
    }
}
