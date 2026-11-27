#include "context_builder.h"
#include "font_builder.h"
#include "gsub_font.h"
#include "test.h"

#include "text/context_match.h"
#include "text/glyph_buffer.h"
#include "text/glyph_definitions.h"
#include "text/layout_table.h"
#include "text/shaping_glyph.h"
#include "text/substitution_lookup.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

// Contextual rules matched at a glyph, as HarfBuzz's chain_context_apply_lookup and context_apply_lookup
// (hb-ot-layout-gsubgpos.hh): the input as a ligature's components, the lookahead ahead in the input, the backtrack
// behind in what the pass wrote; each format's way of naming glyphs; the first rule of a set and the first subtable
// winning; what backtrack and lookahead pass over. Glyphs set in a buffer by hand, their classes their own; a rule is
// told by its first record's lookup index.

namespace {

using test::ContextRuleFields;
using test::coverageFormat1;
using test::gsubType::chainedContext;
using test::gsubType::context;

constexpr bool chained = true;
constexpr char32_t zeroWidthNonJoiner = 0x200C;
constexpr std::uint16_t ignorableGlyph = 9;
constexpr std::uint16_t markGlyph = 8;

const text::GlyphDefinitions noDefinitions;

text::ShapingGlyph glyphOf(std::uint16_t glyph) {
    const text::GlyphClass glyphClass = glyph == markGlyph ? text::GlyphClass::Mark : text::GlyphClass::Base;
    return {.glyph = glyph, .properties = {.glyphClass = glyphClass}};
}

text::ShapingGlyph nonJoiner() {
    return {.glyph = ignorableGlyph, .codePoint = zeroWidthNonJoiner, .defaultIgnorable = true};
}

// A buffer of these glyphs, the first `written` of them already written as they are, the pass at the next.
text::GlyphBuffer bufferOf(const std::vector<text::ShapingGlyph>& glyphs, std::size_t written = 0) {
    text::GlyphBuffer buffer;
    buffer.glyphs() = glyphs;
    buffer.startPass();
    for (std::size_t index = 0; index < written; ++index) {
        buffer.copyCurrent();
    }
    return buffer;
}

text::GlyphBuffer bufferOf(const std::vector<std::uint16_t>& glyphs, std::size_t written = 0) {
    std::vector<text::ShapingGlyph> shaping;
    for (std::uint16_t glyph : glyphs) {
        shaping.push_back(glyphOf(glyph));
    }
    return bufferOf(shaping, written);
}

// The font's lookup 0 of these subtables, kept with its font, which its views need.
struct ContextLookup {
    test::OpenedFont font;
    text::SubstitutionLookup lookup;
};

ContextLookup lookupOf(std::uint16_t type, const std::vector<std::vector<std::uint8_t>>& subtables,
                       std::uint16_t flag = 0) {
    test::OpenedFont font = test::gsubFont({.characters = {U'A', U'B', U'C', U'D', U'E', U'F', U'G', U'H', U'I'},
                                            .lookups = {{.type = type, .flag = flag, .subtables = subtables}}});
    text::SubstitutionLookup lookup = test::lookupOf(font, 0);
    return {.font = std::move(font), .lookup = lookup};
}

// The rule told by its records' first lookup index, the input's positions and its end; nothing when none matched.
struct Matched {
    std::uint16_t rule = 0;
    std::vector<std::size_t> positions;
    std::size_t inputEnd = 0;

    bool operator==(const Matched&) const = default;
};

std::optional<Matched> matched(const ContextLookup& lookup, const text::GlyphBuffer& buffer) {
    const std::optional<text::ContextMatch> match = text::matchContext(lookup.lookup, buffer, noDefinitions);
    if (!match) {
        return std::nullopt;
    }
    const std::size_t count = match->rule.inputCount();
    return Matched{
        .rule = match->rule.record(0).lookupIndex,
        .positions = {match->input.positions.begin(), match->input.positions.begin() + std::ptrdiff_t(count)},
        .inputEnd = match->inputEnd};
}

ContextRuleFields ruleOf(std::uint16_t name, ContextRuleFields fields) {
    fields.records = {{.sequenceIndex = 0, .lookupIndex = name}};
    return fields;
}

// A chained format 1 subtable covering `first`, its one set of these rules.
std::vector<std::uint8_t> chainedRules(std::uint16_t first, const std::vector<ContextRuleFields>& rules) {
    return test::contextFormat1(chained, coverageFormat1({first}), {rules});
}

} // namespace

// Backtrack 1, input 2 3, lookahead 4: matched at 2 with 1 written behind; not with nothing behind, another glyph
// ahead, or the input cut short.
TEST(chainedRuleMatchesAllThree) {
    const ContextLookup lookup = lookupOf(
        chainedContext, {chainedRules(2, {ruleOf(7, {.backtrack = {1}, .laterInput = {3}, .lookahead = {4}})})});
    CHECK(matched(lookup, bufferOf({1, 2, 3, 4}, 1)) == (Matched{.rule = 7, .positions = {1, 2}, .inputEnd = 3}));
    CHECK(!matched(lookup, bufferOf({2, 3, 4})));
    CHECK(!matched(lookup, bufferOf({5, 2, 3, 4}, 1)));
    CHECK(!matched(lookup, bufferOf({1, 2, 3, 5}, 1)));
    CHECK(!matched(lookup, bufferOf({1, 2, 3}, 1)));
    CHECK(!matched(lookup, bufferOf({1, 2}, 1)));
    CHECK(!matched(lookup, bufferOf({1, 3, 3, 4}, 1)));
}

// The backtrack is stored nearest glyph first and read back through what was written, not the input: a glyph written
// in 1's place is what it sees.
TEST(backtrackReadsTheOutput) {
    const ContextLookup lookup = lookupOf(chainedContext, {chainedRules(3, {ruleOf(7, {.backtrack = {2, 1}})})});
    CHECK(matched(lookup, bufferOf({1, 2, 3}, 2)) == (Matched{.rule = 7, .positions = {2}, .inputEnd = 3}));
    CHECK(!matched(lookup, bufferOf({2, 1, 3}, 2)));
    text::GlyphBuffer replaced = bufferOf({1, 2, 3});
    replaced.write(glyphOf(5));
    replaced.skipTo(1);
    replaced.copyCurrent();
    CHECK(!matched(lookup, replaced));
    text::GlyphBuffer madeOne = bufferOf({5, 2, 3});
    madeOne.write(glyphOf(1));
    madeOne.skipTo(1);
    madeOne.copyCurrent();
    CHECK(matched(lookup, madeOne).has_value());
}

// The lookahead is read in logical order from after the input's last glyph.
TEST(lookaheadInLogicalOrder) {
    const ContextLookup lookup = lookupOf(chainedContext, {chainedRules(1, {ruleOf(7, {.lookahead = {2, 3}})})});
    CHECK(matched(lookup, bufferOf({1, 2, 3})) == (Matched{.rule = 7, .positions = {0}, .inputEnd = 1}));
    CHECK(!matched(lookup, bufferOf({1, 3, 2})));
}

// A set's rules are tried in order, the first that matches winning; past one that fails, the next.
TEST(firstMatchingRuleWins) {
    const ContextLookup lookup =
        lookupOf(chainedContext,
                 {chainedRules(1, {ruleOf(5, {.laterInput = {2, 4}}), ruleOf(6, {.laterInput = {2}}), ruleOf(7, {})})});
    CHECK(matched(lookup, bufferOf({1, 2, 4})) == (Matched{.rule = 5, .positions = {0, 1, 2}, .inputEnd = 3}));
    CHECK(matched(lookup, bufferOf({1, 2, 3})) == (Matched{.rule = 6, .positions = {0, 1}, .inputEnd = 2}));
    CHECK(matched(lookup, bufferOf({1, 3})) == (Matched{.rule = 7, .positions = {0}, .inputEnd = 1}));
}

// The lookup's subtables are tried in order: one covering the glyph but matching no rule passes to the next; the
// first that matches wins.
TEST(firstMatchingSubtableWins) {
    const ContextLookup lookup =
        lookupOf(chainedContext, {chainedRules(1, {ruleOf(5, {.lookahead = {4}})}), chainedRules(1, {ruleOf(6, {})}),
                                  chainedRules(1, {ruleOf(7, {})})});
    CHECK(matched(lookup, bufferOf({1, 4})) == (Matched{.rule = 5, .positions = {0}, .inputEnd = 1}));
    CHECK(matched(lookup, bufferOf({1, 3})) == (Matched{.rule = 6, .positions = {0}, .inputEnd = 1}));
    CHECK(!matched(lookup, bufferOf({2, 1})));
}

// A context subtable (type 5) has its input alone.
TEST(contextRuleMatchesInput) {
    const ContextLookup lookup = lookupOf(
        context, {test::contextFormat1(false, coverageFormat1({1}), {std::vector{ruleOf(7, {.laterInput = {2}})}})});
    CHECK(matched(lookup, bufferOf({3, 1, 2}, 1)) == (Matched{.rule = 7, .positions = {1, 2}, .inputEnd = 3}));
    CHECK(!matched(lookup, bufferOf({1, 3})));
}

// Format 2 names classes, each sequence by its own ClassDef: backtrack class 1 is 4 and 5, input class 1 is 2 and 3,
// lookahead class 2 is 6.
TEST(classRuleMatchesByClass) {
    const ContextLookup lookup =
        lookupOf(chainedContext,
                 {test::contextFormat2(
                     {.coverage = coverageFormat1({1}),
                      .backtrackClassDef = test::classDefFormat1(4, {1, 1}),
                      .inputClassDef = test::classDefFormat1(1, {2, 1, 1}),
                      .lookaheadClassDef = test::classDefFormat1(6, {2}),
                      .sets = {std::nullopt, std::nullopt,
                               std::vector{ruleOf(7, {.backtrack = {1}, .laterInput = {1}, .lookahead = {2}})}}})});
    CHECK(matched(lookup, bufferOf({5, 1, 3, 6}, 1)) == (Matched{.rule = 7, .positions = {1, 2}, .inputEnd = 3}));
    CHECK(matched(lookup, bufferOf({4, 1, 2, 6}, 1)).has_value());
    CHECK(!matched(lookup, bufferOf({6, 1, 2, 6}, 1)));
    CHECK(!matched(lookup, bufferOf({4, 1, 1, 6}, 1)));
    CHECK(!matched(lookup, bufferOf({4, 1, 2, 5}, 1)));
}

// Format 3 names a Coverage a position, the input's first starting the match.
TEST(coverageRuleMatchesByCoverage) {
    const ContextLookup lookup =
        lookupOf(chainedContext, {test::contextFormat3({.backtrack = {coverageFormat1({1, 2})},
                                                        .input = {coverageFormat1({3}), coverageFormat1({4, 5})},
                                                        .lookahead = {coverageFormat1({6})},
                                                        .records = {{.sequenceIndex = 0, .lookupIndex = 7}}})});
    CHECK(matched(lookup, bufferOf({2, 3, 5, 6}, 1)) == (Matched{.rule = 7, .positions = {1, 2}, .inputEnd = 3}));
    CHECK(!matched(lookup, bufferOf({2, 4, 5, 6}, 1)));
    CHECK(!matched(lookup, bufferOf({3, 3, 5, 6}, 1)));
}

// Backtrack, input and lookahead pass over the marks the flag skips; the input keeps their positions out.
TEST(contextPassesOverSkippedMarks) {
    const ContextLookup lookup = lookupOf(
        chainedContext, {chainedRules(2, {ruleOf(7, {.backtrack = {1}, .laterInput = {3}, .lookahead = {4}})})},
        text::lookupFlag::ignoreMarks);
    CHECK(matched(lookup, bufferOf({1, markGlyph, 2, markGlyph, 3, markGlyph, 4}, 2)) ==
          (Matched{.rule = 7, .positions = {2, 4}, .inputEnd = 5}));
    const ContextLookup strict = lookupOf(
        chainedContext, {chainedRules(2, {ruleOf(7, {.backtrack = {1}, .laterInput = {3}, .lookahead = {4}})})});
    CHECK(!matched(strict, bufferOf({1, markGlyph, 2, 3, 4}, 2)));
    CHECK(!matched(strict, bufferOf({1, 2, 3, markGlyph, 4}, 1)));
}

// ZWNJ is passed over behind and ahead (ignore_zwnj in the context) but blocks the input, as in a ligature.
TEST(contextRulePassesOverNonJoiner) {
    const ContextLookup lookup = lookupOf(
        chainedContext, {chainedRules(2, {ruleOf(7, {.backtrack = {1}, .laterInput = {3}, .lookahead = {4}})})});
    CHECK(matched(lookup, bufferOf({glyphOf(1), nonJoiner(), glyphOf(2), glyphOf(3), nonJoiner(), glyphOf(4)}, 2))
              .has_value());
    CHECK(!matched(lookup, bufferOf({glyphOf(1), glyphOf(2), nonJoiner(), glyphOf(3), glyphOf(4)}, 1)));
}

// An input of 64 glyphs may match; of 65, never (HB_MAX_CONTEXT_LENGTH).
TEST(contextInputOfAtMost64) {
    const ContextLookup longest =
        lookupOf(chainedContext, {chainedRules(1, {ruleOf(7, {.laterInput = std::vector<std::uint16_t>(63, 1)})})});
    CHECK(matched(longest, bufferOf(std::vector<std::uint16_t>(64, 1))).has_value());
    const ContextLookup tooLong =
        lookupOf(chainedContext, {chainedRules(1, {ruleOf(7, {.laterInput = std::vector<std::uint16_t>(64, 1)})})});
    CHECK(!matched(tooLong, bufferOf(std::vector<std::uint16_t>(65, 1))));
}
