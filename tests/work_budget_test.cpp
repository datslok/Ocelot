#include "context_fonts.h"
#include "font_builder.h"
#include "test.h"

#include "text/glyph_buffer.h"
#include "text/glyph_definitions.h"
#include "text/lookup_plan.h"
#include "text/substitution.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

// HarfBuzz's work budget (hb_buffer_t::max_ops, docs/research/CONTEXTUAL_SUBSTITUTION.md): its size for a run, and
// what substitution charges against it, each on a budget set by hand so the charge that runs it out is the one
// tested. Out of budget, shaping stops and the lookup it was in is undone, as at the growth cap.

namespace {

using test::chainOf;
using test::contextFont;
using test::contextLookup;
using test::Glyphs;
using test::glyphsShaped;
using test::harfBuzzDifference;
using test::letterA;
using test::letterB;
using test::letterC;
using test::multipleLookup;
using test::singleLookup;

struct Applied {
    Glyphs glyphs;
    std::int64_t left = 0;
};

// The font's substitutions applied to glyphs given by hand, a cluster each, with this budget: what they made and
// the budget left.
Applied appliedWithBudget(const test::OpenedFont& font, const Glyphs& run, std::int64_t budget) {
    const text::Substitution substitution =
        text::Substitution::read(font.font, text::tagOf("latn"), text::tagOf("ENG "), text::latinSubstitutionFeatures);
    const text::GlyphDefinitions definitions = text::readGlyphDefinitions(font.font).value();
    text::GlyphBuffer buffer;
    for (std::size_t index = 0; index < run.size(); ++index) {
        buffer.glyphs().push_back({.glyph = run[index], .cluster = static_cast<std::uint32_t>(index)});
    }
    buffer.setBudget(budget);
    substitution.apply(buffer, definitions);
    Applied applied{.glyphs = {}, .left = buffer.budget()};
    for (const text::ShapingGlyph& glyph : buffer.glyphs()) {
        applied.glyphs.push_back(glyph.glyph);
    }
    return applied;
}

} // namespace

// A run's budget (hb_buffer_t::enter): 65536 operations a glyph, at least 524288, at most 0x3FFFFFFF.
TEST(workBudgetSize) {
    CHECK_EQUAL(text::operationBudgetFor(0), std::int64_t{524288});
    CHECK_EQUAL(text::operationBudgetFor(8), std::int64_t{524288});
    CHECK_EQUAL(text::operationBudgetFor(9), std::int64_t{589824});
    CHECK_EQUAL(text::operationBudgetFor(16383), std::int64_t{1073676288});
    CHECK_EQUAL(text::operationBudgetFor(16384), std::int64_t{0x3FFFFFFF});
    CHECK_EQUAL(text::operationBudgetFor(std::numeric_limits<std::size_t>::max()), std::int64_t{0x3FFFFFFF});
}

// Each pass is charged the run's length / 16 before it starts (apply_string): 32 glyphs cost 2, 15 nothing. Out of
// budget, the pass does not run.
TEST(workBudgetChargesEachPass) {
    const test::OpenedFont font = contextFont({singleLookup({letterA}, 1)}, {0});
    const Applied enough = appliedWithBudget(font, Glyphs(32, letterA), 2);
    CHECK(enough.glyphs == Glyphs(32, letterB));
    CHECK_EQUAL(enough.left, std::int64_t{0});
    const Applied tooLittle = appliedWithBudget(font, Glyphs(32, letterA), 1);
    CHECK(tooLittle.glyphs == Glyphs(32, letterA));
    CHECK_EQUAL(tooLittle.left, std::int64_t{-1});
    const Applied shortRun = appliedWithBudget(font, Glyphs(15, letterA), 0);
    CHECK(shortRun.glyphs == Glyphs(15, letterB));
    CHECK_EQUAL(shortRun.left, std::int64_t{0});
}

// A lookup its digest rules out runs no pass and costs nothing.
TEST(workBudgetSkipsLookupsRuledOut) {
    const test::OpenedFont font = contextFont({singleLookup({letterA}, 1)}, {0});
    const Applied applied = appliedWithBudget(font, Glyphs(32, letterC), 0);
    CHECK(applied.glyphs == Glyphs(32, letterC));
    CHECK_EQUAL(applied.left, std::int64_t{0});
}

// The pass is charged the length it starts with: A made 32 B's costs the second lookup 2. Out of budget there, the
// first lookup's work is kept and the second's not done.
TEST(workBudgetChargesTheGrownLength) {
    const test::OpenedFont font =
        contextFont({multipleLookup(letterA, Glyphs(32, letterB)), singleLookup({letterB}, 1)}, {0, 1});
    const Applied enough = appliedWithBudget(font, {letterA}, 2);
    CHECK(enough.glyphs == Glyphs(32, letterC));
    CHECK_EQUAL(enough.left, std::int64_t{0});
    const Applied tooLittle = appliedWithBudget(font, {letterA}, 1);
    CHECK(tooLittle.glyphs == Glyphs(32, letterB));
    CHECK_EQUAL(tooLittle.left, std::int64_t{-1});
}

// Each nested lookup costs 1 (recurse): three deep cost 3. With 2, the third finds the budget at 0 and the records
// end (apply_lookup), then moving past the input runs it out, and the whole lookup is undone.
TEST(workBudgetChargesEachNestedLookup) {
    const test::OpenedFont font = contextFont(chainOf(3), {0});
    const Applied enough = appliedWithBudget(font, {letterA}, 3);
    CHECK(enough.glyphs == (Glyphs{letterB}));
    CHECK_EQUAL(enough.left, std::int64_t{0});
    const Applied tooLittle = appliedWithBudget(font, {letterA}, 2);
    CHECK(tooLittle.glyphs == (Glyphs{letterA}));
    CHECK_EQUAL(tooLittle.left, std::int64_t{-1});
}

// The nesting limit is checked before the budget: past 64 deep, the 65th lookup is refused uncharged.
TEST(workBudgetNestingCheckedFirst) {
    const test::OpenedFont font = contextFont(chainOf(65), {0});
    const Applied applied = appliedWithBudget(font, {letterA}, 1000);
    CHECK(applied.glyphs == (Glyphs{letterA}));
    CHECK_EQUAL(applied.left, std::int64_t{1000 - 64});
}

// A record past the input costs 1, as a rule may carry 65535 of them: with 1, it leaves the budget at 0, so the
// next record's lookup is not applied and moving past the input runs it out.
TEST(workBudgetChargesRecordsPastInput) {
    const test::OpenedFont font = contextFont(
        {contextLookup({.input = {{letterA}}, .records = {{5, 1}, {0, 1}}}), singleLookup({letterA}, 1)}, {0});
    const Applied enough = appliedWithBudget(font, {letterA}, 2);
    CHECK(enough.glyphs == (Glyphs{letterB}));
    CHECK_EQUAL(enough.left, std::int64_t{0});
    const Applied tooLittle = appliedWithBudget(font, {letterA}, 1);
    CHECK(tooLittle.glyphs == (Glyphs{letterA}));
    CHECK_EQUAL(tooLittle.left, std::int64_t{-1});
}

// A record at a glyph an earlier one deleted costs 1 too: moving to B, the lookup deleting it, then the record at
// it, 3 in all.
TEST(workBudgetChargesRecordsAtDeletedGlyphs) {
    const test::OpenedFont font =
        contextFont({contextLookup({.input = {{letterA}, {letterB}}, .records = {{1, 1}, {1, 2}}}),
                     multipleLookup(letterB, {}), singleLookup({letterA, letterB}, 2)},
                    {0});
    const Applied enough = appliedWithBudget(font, {letterA, letterB}, 3);
    CHECK(enough.glyphs == (Glyphs{letterA}));
    CHECK_EQUAL(enough.left, std::int64_t{0});
    const Applied tooLittle = appliedWithBudget(font, {letterA, letterB}, 2);
    CHECK(tooLittle.glyphs == (Glyphs{letterA, letterB}));
    CHECK_EQUAL(tooLittle.left, std::int64_t{-1});
}

// A budget at 0 ends the records before a nested lookup is charged (apply_lookup's max_ops <= 0), then moving past
// the input's two glyphs costs 2. With 2, the lookup costs 1 and moving past B the other.
TEST(workBudgetAtZeroEndsTheRecords) {
    const test::OpenedFont font = contextFont(
        {contextLookup({.input = {{letterA}, {letterB}}, .records = {{0, 1}}}), singleLookup({letterA}, 1)}, {0});
    const Applied atZero = appliedWithBudget(font, {letterA, letterB}, 0);
    CHECK(atZero.glyphs == (Glyphs{letterA, letterB}));
    CHECK_EQUAL(atZero.left, std::int64_t{-2});
    const Applied enough = appliedWithBudget(font, {letterA, letterB}, 2);
    CHECK(enough.glyphs == (Glyphs{letterB, letterB}));
    CHECK_EQUAL(enough.left, std::int64_t{0});
}

namespace {

// A rule at A of 65535 records, each applying lookup 0, A to B, at A: each record costs 1, the second also moving
// back over the B the first made, and moving past the input 1 more, 65537 an A. Its 256 KB come after every table a
// 16-bit offset points to: lookup 0 first, a format 1 subtable writing its Coverage before its rule.
test::OpenedFont costlyFont() {
    const std::vector<test::LookupRecord> records(65535, {.sequenceIndex = 0, .lookupIndex = 0});
    const test::LayoutLookup costly = {
        .type = test::gsubType::chainedContext,
        .subtables = {test::contextFormat1(true, test::coverageFormat1({letterA}), {{{{.records = records}}}})}};
    return contextFont({singleLookup({letterA}, 1), costly}, {1});
}

} // namespace

// The shaper gives each run its budget, at least 524288: seven A's cost 458759 and are made B's as by HarfBuzz; eight
// cost 524296, past it, so shaping stops and the lookup is undone.
TEST(workBudgetGivenEachRun) {
    const test::OpenedFont font = costlyFont();
    CHECK(glyphsShaped(font, u"AAAAAAA") == Glyphs(7, letterB));
    CHECK_EQUAL(harfBuzzDifference(font, u"AAAAAAA"), "");
    CHECK(glyphsShaped(font, u"AAAAAAAA") == Glyphs(8, letterA));
}

namespace {

// A font whose work doubles each level, the case the budget is for: lookup 0 at A makes it B (the last lookup), then
// applies the chain at lookup 1 to that B, so a lookup undone shows A again. Lookups 1 to depth each apply the next
// twice at A or B, so the leaf, lookup depth + 1, a substitution of C that leaves both alone, is reached 2^depth
// times; without a budget, 64 deep would never end.
test::OpenedFont doublingFont(std::uint16_t depth) {
    const auto last = static_cast<std::uint16_t>(depth + 2);
    std::vector<test::LayoutLookup> lookups = {contextLookup({.input = {{letterA}}, .records = {{0, last}, {0, 1}}})};
    for (std::uint16_t level = 1; level <= depth; ++level) {
        const auto next = static_cast<std::uint16_t>(level + 1);
        lookups.push_back(contextLookup({.input = {{letterA, letterB}}, .records = {{0, next}, {0, next}}}));
    }
    lookups.push_back(singleLookup({letterC}, 1));
    lookups.push_back(singleLookup({letterA}, 1));
    return contextFont(lookups, {0});
}

} // namespace

// Each level costs 1 a nested lookup and 1 a context lookup moving past its glyph, 3 * 2^depth in all: 17 deep cost
// 393216 and fit a run's 524288, A made B as by HarfBuzz; 18 deep would cost 786432, so the work stops one past the
// budget and the lookup is undone, A again, where HarfBuzz keeps the B made before (Substitution::apply).
TEST(workBudgetStopsADoublingFont) {
    const std::int64_t budget = text::operationBudgetFor(1);
    const test::OpenedFont fits = doublingFont(17);
    CHECK(glyphsShaped(fits, u"A") == (Glyphs{letterB}));
    CHECK_EQUAL(appliedWithBudget(fits, {letterA}, budget).left, budget - 393216);
    CHECK_EQUAL(harfBuzzDifference(fits, u"A"), "");
    const test::OpenedFont runsOut = doublingFont(18);
    CHECK(glyphsShaped(runsOut, u"A") == (Glyphs{letterA}));
    CHECK_EQUAL(appliedWithBudget(runsOut, {letterA}, budget).left, std::int64_t{-1});
}
