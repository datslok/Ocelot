#include "file_names.h"
#include "font_builder.h"
#include "font_dump.h"
#include "gsub_font.h"
#include "test.h"

#include "base/byte_view.h"
#include "platform/mapped_file.h"
#include "platform/system_fonts.h"
#include "text/character_map.h"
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
// first matching subtable deciding, extensions, and each refusal, on subtables written by hand; then the subtables'
// caches, by hand and against no cache in every system face.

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

text::PairLookup readOrFail(const std::vector<std::vector<std::uint8_t>>& subtables) {
    const auto lookup = text::PairLookup::read(lookupOf(subtables));
    REQUIRE(lookup.has_value());
    return *lookup;
}

// The bytes a BuiltLookup views, made before it.
struct SubtableBytes {
    std::vector<std::vector<std::uint8_t>> subtableBytes;
};

// A pair lookup and the subtables it views, kept together, as a lookup views bytes that must outlive it. Not
// copyable: a copy would view the other's bytes.
class BuiltLookup : private SubtableBytes, public text::PairLookup {
public:
    explicit BuiltLookup(std::vector<std::vector<std::uint8_t>> bytes)
        : SubtableBytes{std::move(bytes)}, text::PairLookup(readOrFail(subtableBytes)) {}
    BuiltLookup(const BuiltLookup&) = delete;
    BuiltLookup& operator=(const BuiltLookup&) = delete;
};

BuiltLookup readLookup(std::vector<std::vector<std::uint8_t>> subtables) {
    return BuiltLookup(std::move(subtables));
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
    const BuiltLookup lookup = readLookup({test::pairPosFormat1(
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
    const BuiltLookup lookup = readLookup({test::pairPosFormat2(classPairs())});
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
    const BuiltLookup lookup = readLookup({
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
    const BuiltLookup lookup = readLookup({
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

namespace {

// Format 1 covering glyphs 1 to 301, each glyph's PairSet kerning it before glyph 1 by minus its own number: glyph 256
// is Coverage index 255, the one a cache keeps for "not covered", and glyph 301 index 300, too wide to keep.
BuiltLookup manyLeftGlyphs() {
    std::vector<std::uint16_t> covered;
    std::vector<std::vector<test::PairRecord>> pairSets;
    for (std::uint16_t glyph = 1; glyph <= 301; ++glyph) {
        covered.push_back(glyph);
        pairSets.push_back({{.secondGlyph = 1, .first = {.xAdvance = static_cast<std::int16_t>(-glyph)}}});
    }
    return readLookup({test::pairPosFormat1(xAdvance, 0, test::coverageFormat1(covered), pairSets)});
}

// Format 2 whose glyph 1 is class 300 on the side given and glyph 257, sharing its slot, class 5; one class on the
// other side. Cell (class) kerns by -(class + 1).
BuiltLookup wideClasses(bool onFirstSide) {
    const auto wide = test::classDefFormat2({
        {.startGlyph = 1, .endGlyph = 1, .value = 300},
        {.startGlyph = 257, .endGlyph = 257, .value = 5},
    });
    test::PairPosFormat2 fields{
        .coverage = test::coverageFormat1({1, 2, 257}),
        .classDef1 = onFirstSide ? wide : test::classDefFormat1(0, {}),
        .classDef2 = onFirstSide ? test::classDefFormat1(0, {}) : wide,
        .class1Count = static_cast<std::uint16_t>(onFirstSide ? 301 : 1),
        .class2Count = static_cast<std::uint16_t>(onFirstSide ? 1 : 301),
    };
    for (std::int16_t glyphClass = 0; glyphClass <= 300; ++glyphClass) {
        fields.matrix.push_back(
            {test::PairValue{.xAdvance = static_cast<std::int16_t>(-glyphClass - 1)}, test::PairValue{}});
    }
    return readLookup({test::pairPosFormat2(fields)});
}

// The glyphs of printable ASCII and Latin-1's letters the face maps.
std::vector<std::uint16_t> latinGlyphs(const text::Font& font) {
    std::vector<std::uint16_t> glyphs;
    const auto map = text::readCharacterMap(font);
    if (!map) {
        return glyphs;
    }
    for (char32_t codePoint = 0x20; codePoint <= 0xFF; ++codePoint) {
        if (codePoint >= 0x7F && codePoint < 0xC0) {
            continue;
        }
        if (const std::uint16_t glyph = map->glyphFor(codePoint); glyph != 0) {
            glyphs.push_back(glyph);
        }
    }
    return glyphs;
}

// The first pair a pair subtable of the table answers differently through its caches than without, or "": each pair
// of the glyphs asked twice in a row (the second from the caches), then all again, when the slots hold later glyphs.
std::string firstCachedDifference(const text::LayoutTable& gpos, const std::vector<std::uint16_t>& glyphs,
                                  std::size_t& checked) {
    for (std::uint16_t index = 0; index < gpos.lookupCount(); ++index) {
        const auto lookup = gpos.lookup(index);
        if (!lookup || lookup->type != 2) {
            continue;
        }
        for (const base::ByteView& bytes : lookup->subtables) {
            const auto subtable = text::PairSubtable::read(bytes);
            if (!subtable) {
                continue;
            }
            ++checked;
            std::vector<text::MappingCache> caches(subtable->cacheCount());
            for (int pass = 0; pass < 2; ++pass) {
                for (const std::uint16_t left : glyphs) {
                    for (const std::uint16_t right : glyphs) {
                        const auto want = subtable->adjustment(left, right);
                        for (int ask = 0; ask < (pass == 0 ? 2 : 1); ++ask) {
                            if (subtable->adjustment(left, right, caches.data()) != want) {
                                return std::format("lookup {} pair {} {}", index, left, right);
                            }
                        }
                    }
                }
            }
        }
    }
    return "";
}

} // namespace

// Through the Coverage cache: glyphs sharing a slot (45 and 301, 46 and 302), indices 255 and 300 that are not kept,
// and glyphs not covered (302, 0), each asked in turn and again, give what the subtable says.
TEST(pairLookupCoverageCache) {
    const BuiltLookup lookup = manyLeftGlyphs();
    for (int round = 0; round < 3; ++round) {
        CHECK(kernOf(lookup, 45, 1) == -45);
        CHECK(kernOf(lookup, 301, 1) == -301);
        CHECK(kernOf(lookup, 256, 1) == -256);
        CHECK(kernOf(lookup, 302, 1) == std::nullopt);
        CHECK(kernOf(lookup, 46, 1) == -46);
        CHECK(kernOf(lookup, 0, 1) == std::nullopt);
        CHECK(kernOf(lookup, 255, 1) == -255);
        CHECK(kernOf(lookup, 45, 2) == std::nullopt);
    }
}

// Through the class caches: class 300 is not kept, class 5 of glyph 257 sharing its slot is; on either side.
TEST(pairLookupClassCaches) {
    const BuiltLookup first = wideClasses(true);
    const BuiltLookup second = wideClasses(false);
    for (int round = 0; round < 3; ++round) {
        CHECK(kernOf(first, 1, 9) == -301);
        CHECK(kernOf(first, 257, 9) == -6);
        CHECK(kernOf(first, 2, 9) == -1);
        CHECK(kernOf(second, 2, 1) == -301);
        CHECK(kernOf(second, 2, 257) == -6);
        CHECK(kernOf(second, 2, 9) == -1);
    }
}

// Subtables past the eighth have no caches and still answer. Each of ten covers its own left glyph (1 to 10),
// formats 1 and 2 in turn so the caches each takes differ, and kerns it before glyph 50 by minus ten and its number;
// glyph 1 and glyph 257 of the first subtable's slot never match the others.
TEST(pairLookupPastCachedSubtables) {
    std::vector<std::vector<std::uint8_t>> subtables;
    for (std::uint16_t index = 0; index < 10; ++index) {
        const auto left = static_cast<std::uint16_t>(1 + index);
        const auto kern = static_cast<std::int16_t>(-10 - left);
        const test::PairPosFormat2 classes{
            .coverage = test::coverageFormat1({left}),
            .classDef1 = test::classDefFormat1(0, {}),
            .classDef2 = test::classDefFormat1(0, {}),
            .class1Count = 1,
            .class2Count = 1,
            .matrix = {{test::PairValue{.xAdvance = kern}, test::PairValue{}}},
        };
        subtables.push_back(index % 2 == 0 ? test::pairPosFormat1(xAdvance, 0, test::coverageFormat1({left}),
                                                                  {{{.secondGlyph = 50, .first = {.xAdvance = kern}}}})
                                           : test::pairPosFormat2(classes));
    }
    const BuiltLookup lookup = readLookup(subtables);
    for (int round = 0; round < 2; ++round) {
        for (std::uint16_t left = 1; left <= 10; ++left) {
            CHECK(kernOf(lookup, left, 50) == -10 - left);
        }
        CHECK(kernOf(lookup, 257, 50) == std::nullopt);
        CHECK(kernOf(lookup, 11, 50) == std::nullopt);
    }
}

// Every pair subtable of every system face's GPOS, over the pairs of its Latin glyphs, answers through its caches as
// without them.
TEST(pairLookupCachesAsNoCacheInSystemFaces) {
    std::size_t checked = 0;
    std::vector<std::string> wrong;
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        const auto file = platform::MappedFile::open(face.path);
        REQUIRE(file.has_value());
        const auto font = text::openFont(base::ByteView(file->bytes()), face.faceIndex);
        REQUIRE(font.has_value());
        const auto gpos = text::readGpos(*font);
        if (!gpos) {
            continue;
        }
        if (const std::string difference = firstCachedDifference(*gpos, latinGlyphs(*font), checked);
            !difference.empty()) {
            wrong.push_back(
                std::format("{} face {}: {}", test::lowercaseFileName(face.path), face.faceIndex, difference));
        }
    }
    CHECK(checked > 200);
    CHECK_EQUAL(wrong.size(), 0u);
    for (std::size_t index = 0; index < wrong.size() && index < 10; ++index) {
        CHECK_EQUAL(wrong[index], "");
    }
}
