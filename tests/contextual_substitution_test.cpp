#include "context_builder.h"
#include "font_builder.h"
#include "gsub_font.h"
#include "shaper_comparison.h"
#include "test.h"

#include "text/glyph_definitions.h"
#include "text/shaper.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// A contextual rule's records applied as HarfBuzz's apply_lookup does (hb-ot-layout-gsubgpos.hh): each in its order at
// its glyph of the matched input, the lookup it names under its own flag, later positions shifted by HarfBuzz's rule
// when the glyph count changes, nesting 64 deep. On fonts written by hand, each checked against HarfBuzz.

namespace {

using test::differenceWithoutOffsets;
using test::glyphsOf;
using test::shaped;
using test::gsubType::chainedContext;
using test::gsubType::ligature;
using test::gsubType::multiple;
using test::gsubType::single;

// Glyphs 1 to 4 are A to D, 5 is U+0301 COMBINING ACUTE ACCENT (a mark by its General_Category), 6 to 8 no
// character's.
constexpr std::uint16_t letterA = 1;
constexpr std::uint16_t letterB = 2;
constexpr std::uint16_t letterC = 3;
constexpr std::uint16_t letterD = 4;
constexpr std::uint16_t acute = 5;
constexpr std::uint16_t extra6 = 6;
constexpr std::uint16_t extra7 = 7;
constexpr std::uint16_t extra8 = 8;
constexpr char16_t acuteAccent = 0x0301;

using Glyphs = std::vector<std::uint16_t>;

// One position of a format 3 rule: the glyphs its Coverage lists.
using Position = std::vector<std::uint16_t>;

std::vector<std::vector<std::uint8_t>> coverages(const std::vector<Position>& positions) {
    std::vector<std::vector<std::uint8_t>> result;
    for (const Position& position : positions) {
        result.push_back(test::coverageFormat1(position));
    }
    return result;
}

struct ContextFields {
    std::vector<Position> backtrack = {};
    std::vector<Position> input = {};
    std::vector<Position> lookahead = {};
    std::vector<test::LookupRecord> records = {};
};

std::vector<std::uint8_t> contextSubtable(const ContextFields& fields) {
    return test::contextFormat3({.chained = true,
                                 .backtrack = coverages(fields.backtrack),
                                 .input = coverages(fields.input),
                                 .lookahead = coverages(fields.lookahead),
                                 .records = fields.records});
}

test::LayoutLookup contextLookup(const ContextFields& fields, std::uint16_t flag = 0) {
    return {.type = chainedContext, .flag = flag, .subtables = {contextSubtable(fields)}};
}

test::LayoutLookup singleLookup(const Glyphs& covered, std::int16_t delta) {
    return {.type = single, .subtables = {test::singleSubstFormat1(test::coverageFormat1(covered), delta)}};
}

// Each covered glyph to its own substitute.
test::LayoutLookup substitutesLookup(const Glyphs& covered, const Glyphs& substitutes) {
    return {.type = single, .subtables = {test::singleSubstFormat2(test::coverageFormat1(covered), substitutes)}};
}

test::LayoutLookup multipleLookup(std::uint16_t covered, const Glyphs& sequence) {
    return {.type = multiple, .subtables = {test::multipleSubstFormat1(test::coverageFormat1({covered}), {sequence})}};
}

test::LayoutLookup ligatureLookup(const Glyphs& components, std::uint16_t made, std::uint16_t flag = 0) {
    const Glyphs later(components.begin() + 1, components.end());
    return {.type = ligature,
            .flag = flag,
            .subtables = {test::ligatureSubstFormat1(test::coverageFormat1({components.front()}),
                                                     {{{.glyph = made, .laterComponents = later}}})}};
}

// The feature lists only the planned lookups; the rest are reached through records.
test::OpenedFont contextFont(const std::vector<test::LayoutLookup>& lookups, const std::vector<std::uint16_t>& planned,
                             const std::string& feature = "calt") {
    return test::gsubFont({.characters = {U'A', U'B', U'C', U'D', acuteAccent},
                           .extraGlyphs = 3,
                           .lookups = lookups,
                           .feature = feature,
                           .featureLookups = planned});
}

Glyphs glyphsShaped(const test::OpenedFont& font, std::u16string_view run) {
    text::Shaper shaper = font.latinShaper();
    return glyphsOf(shaped(shaper, run));
}

std::string harfBuzzDifference(const test::OpenedFont& font, std::u16string_view run) {
    text::Shaper shaper = font.latinShaper();
    return differenceWithoutOffsets(shaper, font, run);
}

} // namespace

// A rule's record applies the lookup it names at its glyph of the input, only where backtrack, input and lookahead all
// match: B between A and C becomes D. calt runs, as HarfBuzz runs it for horizontal text.
TEST(contextRecordAppliesNestedLookup) {
    const test::OpenedFont font = contextFont(
        {contextLookup({.backtrack = {{letterA}}, .input = {{letterB}}, .lookahead = {{letterC}}, .records = {{0, 1}}}),
         singleLookup({letterB}, 2)},
        {0});
    CHECK(glyphsShaped(font, u"ABC") == (Glyphs{letterA, letterD, letterC}));
    CHECK(glyphsShaped(font, u"BBC") == (Glyphs{letterB, letterB, letterC}));
    CHECK(glyphsShaped(font, u"ABA") == (Glyphs{letterA, letterB, letterA}));
    for (std::u16string_view run : {u"ABC", u"BBC", u"ABA", u"AABCABC"}) {
        CHECK_EQUAL(harfBuzzDifference(font, run), "");
    }
}

// Each nested lookup gives its level back: 65 matches in one run, each nesting one deep, never reach the limit.
TEST(contextNestingGivenBack) {
    const test::OpenedFont font =
        contextFont({contextLookup({.input = {{letterA}}, .records = {{0, 1}}}), singleLookup({letterA}, 1)}, {0});
    const std::u16string run(65, u'A');
    CHECK(glyphsShaped(font, run) == Glyphs(65, letterB));
    CHECK_EQUAL(harfBuzzDifference(font, run), "");
}

// rclt runs too.
TEST(contextRunsInRclt) {
    const test::OpenedFont font = contextFont(
        {contextLookup({.input = {{letterA}}, .records = {{0, 1}}}), singleLookup({letterA}, 1)}, {0}, "rclt");
    CHECK(glyphsShaped(font, u"A") == (Glyphs{letterB}));
    CHECK_EQUAL(harfBuzzDifference(font, u"A"), "");
}

// Records run in their order, not their positions', each on what the ones before made: B made C, then C made D; A,
// named second, made extra6.
TEST(contextRecordsRunInOrder) {
    const test::OpenedFont font =
        contextFont({contextLookup({.input = {{letterA}, {letterB}}, .records = {{1, 1}, {0, 3}, {1, 2}}}),
                     singleLookup({letterB}, 1), singleLookup({letterC}, 1), singleLookup({letterA}, 5)},
                    {0});
    CHECK(glyphsShaped(font, u"AB") == (Glyphs{extra6, letterD}));
    CHECK_EQUAL(harfBuzzDifference(font, u"AB"), "");
}

// A record past the input, or naming a lookup the font lacks, does nothing, but its rule still wins and the pass moves
// past its input: the second subtable never reaches the B after A, and the lookup that would change A or B is not
// applied.
TEST(contextRecordPastInputDoesNothing) {
    const test::LayoutLookup lookup = {
        .type = chainedContext,
        .subtables = {contextSubtable({.input = {{letterA}, {letterB}}, .records = {{2, 1}, {0, 9}}}),
                      contextSubtable({.input = {{letterB}}, .records = {{0, 1}}})}};
    const test::OpenedFont font = contextFont({lookup, substitutesLookup({letterA, letterB}, {letterC, letterD})}, {0});
    CHECK(glyphsShaped(font, u"AB") == (Glyphs{letterA, letterB}));
    CHECK(glyphsShaped(font, u"B") == (Glyphs{letterD}));
    CHECK_EQUAL(harfBuzzDifference(font, u"AB"), "");
    CHECK_EQUAL(harfBuzzDifference(font, u"B"), "");
}

// A record at a glyph an earlier one deleted does nothing: B, the input's last, deleted, the second record at it finds
// the sequence ended (apply_lookup's "earlier recursed lookups deleted many entries").
TEST(contextRecordAtDeletedGlyphDoesNothing) {
    const test::OpenedFont font =
        contextFont({contextLookup({.input = {{letterA}, {letterB}}, .records = {{1, 1}, {1, 2}}}),
                     multipleLookup(letterB, {}), singleLookup({letterA, letterB}, 2)},
                    {0});
    CHECK(glyphsShaped(font, u"AB") == (Glyphs{letterA}));
    CHECK_EQUAL(harfBuzzDifference(font, u"AB"), "");
}

// A nested lookup runs under its own flag: the rule skips the acute to match A B, but a ligature of A and B with no
// flag finds the acute between them and is not made; one that skips marks too is, the acute written after it.
TEST(contextNestedLookupUnderOwnFlag) {
    const auto rule =
        contextLookup({.input = {{letterA}, {letterB}}, .records = {{0, 1}}}, text::lookupFlag::ignoreMarks);
    const test::OpenedFont plain = contextFont({rule, ligatureLookup({letterA, letterB}, extra6)}, {0});
    const std::u16string run = {u'A', acuteAccent, u'B'};
    CHECK(glyphsShaped(plain, run) == (Glyphs{letterA, acute, letterB}));
    CHECK_EQUAL(harfBuzzDifference(plain, run), "");
    const test::OpenedFont skipping =
        contextFont({rule, ligatureLookup({letterA, letterB}, extra6, text::lookupFlag::ignoreMarks)}, {0});
    CHECK(glyphsShaped(skipping, run) == (Glyphs{extra6, acute}));
    CHECK_EQUAL(harfBuzzDifference(skipping, run), "");
}

// A glyph made into two moves the positions after it on (the spec's "as modified by the actions of preceding"
// records): position 2 is then B and position 3 C.
TEST(contextGrowthShiftsLaterPositions) {
    const test::OpenedFont font = contextFont(
        {contextLookup({.input = {{letterA}, {letterB}, {letterC}}, .records = {{0, 1}, {2, 2}, {3, 2}}}),
         multipleLookup(letterA, {extra6, extra7}), substitutesLookup({letterB, letterC}, {letterD, extra8})},
        {0});
    CHECK(glyphsShaped(font, u"ABC") == (Glyphs{extra6, extra7, letterD, extra8}));
    CHECK_EQUAL(harfBuzzDifference(font, u"ABC"), "");
}

// A glyph deleted is taken, as HarfBuzz takes it, to be the position after the current one: with the acute between A
// and B, the A deleted leaves position 0 on the acute, which the second record then changes, where the spec would
// have it on B.
TEST(contextDeletionShiftsAsHarfBuzz) {
    const test::OpenedFont font =
        contextFont({contextLookup({.input = {{letterA}, {letterB}, {letterC}}, .records = {{0, 1}, {0, 2}}},
                                   text::lookupFlag::ignoreMarks),
                     multipleLookup(letterA, {}), substitutesLookup({letterB, acute}, {letterD, extra8})},
                    {0});
    const std::u16string run = {u'A', acuteAccent, u'B', u'C'};
    CHECK(glyphsShaped(font, run) == (Glyphs{extra8, letterB, letterC}));
    CHECK_EQUAL(harfBuzzDifference(font, run), "");
}

// Shrunk by more than the positions after the current one, a match loses only those (apply_lookup's bound on delta):
// B, C and the lookahead's D made one ligature leave the input A and the ligature, so the second record still finds
// it at position 1.
TEST(contextShrinkBoundedByPositionsLeft) {
    const test::OpenedFont font = contextFont(
        {contextLookup(
             {.input = {{letterA}, {letterB}, {letterC}}, .lookahead = {{letterD}}, .records = {{1, 1}, {1, 2}}}),
         ligatureLookup({letterB, letterC, letterD}, extra6), singleLookup({extra6}, 1)},
        {0});
    CHECK(glyphsShaped(font, u"ABCD") == (Glyphs{letterA, extra7}));
    CHECK_EQUAL(harfBuzzDifference(font, u"ABCD"), "");
}

// Grown past 64 glyphs, a match has its later records dropped (HB_MAX_CONTEXT_LENGTH): A made 64 B's lets the second
// record make the second one D; made 65, none is.
TEST(contextGrowthPast64DropsLaterRecords) {
    const auto rule = contextLookup({.input = {{letterA}}, .records = {{0, 1}, {1, 2}}});
    const test::OpenedFont reaching =
        contextFont({rule, multipleLookup(letterA, Glyphs(64, letterB)), singleLookup({letterB}, 2)}, {0});
    Glyphs made(64, letterB);
    made[1] = letterD;
    CHECK(glyphsShaped(reaching, u"A") == made);
    CHECK_EQUAL(harfBuzzDifference(reaching, u"A"), "");
    const test::OpenedFont passing =
        contextFont({rule, multipleLookup(letterA, Glyphs(65, letterB)), singleLookup({letterB}, 2)}, {0});
    CHECK(glyphsShaped(passing, u"A") == Glyphs(65, letterB));
    CHECK_EQUAL(harfBuzzDifference(passing, u"A"), "");
}

// A nested ligature may take glyphs past the input (the lookahead's here), so the end would fall before it; the pass
// goes on from the ligature, never back before it (chromium 659496). The ligature is then tried again and made
// extra7, but the first ligature, behind, is never tried a second time, which would make it extra8.
TEST(contextNestedLigatureReachesPastInput) {
    const test::LayoutLookup lookup = {
        .type = chainedContext,
        .subtables = {contextSubtable(
                          {.input = {{letterA}, {letterB}}, .lookahead = {{letterC}, {letterD}}, .records = {{0, 1}}}),
                      contextSubtable({.input = {{extra6, extra7}}, .records = {{0, 2}}})}};
    const test::OpenedFont font = contextFont({lookup, ligatureLookup({letterA, letterB, letterC, letterD}, extra6),
                                               substitutesLookup({extra6, extra7}, {extra7, extra8})},
                                              {0});
    CHECK(glyphsShaped(font, u"ABCD") == (Glyphs{extra7}));
    CHECK(glyphsShaped(font, u"ABCDABCD") == (Glyphs{extra7, extra7}));
    CHECK_EQUAL(harfBuzzDifference(font, u"ABCD"), "");
    CHECK_EQUAL(harfBuzzDifference(font, u"ABCDABCD"), "");
}

// A contextual lookup nests too, its backtrack reading what the records before it wrote: A made C, so B after C
// becomes D.
TEST(contextInsideContext) {
    const test::OpenedFont font =
        contextFont({contextLookup({.input = {{letterA}, {letterB}}, .records = {{0, 3}, {1, 1}}}),
                     contextLookup({.backtrack = {{letterC}}, .input = {{letterB}}, .records = {{0, 2}}}),
                     singleLookup({letterB}, 2), singleLookup({letterA}, 2)},
                    {0});
    CHECK(glyphsShaped(font, u"AB") == (Glyphs{letterC, letterD}));
    CHECK_EQUAL(harfBuzzDifference(font, u"AB"), "");
}

namespace {

// Lookups 0 to depth - 1 each naming the next at A, lookup depth making A into B: depth nested lookups deep.
std::vector<test::LayoutLookup> chainOf(std::uint16_t depth) {
    std::vector<test::LayoutLookup> lookups;
    for (std::uint16_t index = 0; index < depth; ++index) {
        lookups.push_back(
            contextLookup({.input = {{letterA}}, .records = {{0, static_cast<std::uint16_t>(index + 1)}}}));
    }
    lookups.push_back(singleLookup({letterA}, 1));
    return lookups;
}

} // namespace

// Nesting 64 deep is applied (HB_MAX_NESTING_LEVEL); one deeper stops shaping, as the growth cap does: the run is left
// as before the lookup, and no later lookup runs (lookup 66, C to D). HarfBuzz leaves its buffer half written then, so
// the second is not compared.
TEST(contextNestingStopsPast64) {
    const test::OpenedFont deepest = contextFont(chainOf(64), {0});
    CHECK(glyphsShaped(deepest, u"A") == (Glyphs{letterB}));
    CHECK_EQUAL(harfBuzzDifference(deepest, u"A"), "");
    std::vector<test::LayoutLookup> tooDeep = chainOf(65);
    tooDeep.push_back(singleLookup({letterC}, 1));
    const test::OpenedFont stopping = contextFont(tooDeep, {0, 66});
    CHECK(glyphsShaped(stopping, u"AC") == (Glyphs{letterA, letterC}));
}

// A lookup naming itself nests until the limit, then stops, never recursing without end (rule 9): A then B or D
// makes B a D and names itself at A, which still matches. What its first record made is undone with it.
TEST(contextNamingItselfStops) {
    const test::OpenedFont font =
        contextFont({contextLookup({.input = {{letterA}, {letterB, letterD}}, .records = {{1, 1}, {0, 0}}}),
                     singleLookup({letterB}, 2)},
                    {0});
    CHECK(glyphsShaped(font, u"AB") == (Glyphs{letterA, letterB}));
}
