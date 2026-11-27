#include "test.h"

#include "text/glyph_definitions.h"
#include "text/glyph_matcher.h"
#include "text/layout_table.h"
#include "text/shaping_glyph.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// The matcher a ligature's components and a contextual rule share, as HarfBuzz's matcher_t, skipping_iterator_t and
// match_input (hb-ot-layout-gsubgpos.hh): what each kind passes over, a glyph the flag skips never matching, the
// steps forward and back, and the ligature checks and component counts of a matched input. On glyphs made by hand,
// their classes their own, as without GDEF.

namespace {

using text::GlyphClass;
using text::Matching;
using text::ShapingGlyph;

constexpr char32_t zeroWidthJoiner = 0x200D;
constexpr char32_t zeroWidthNonJoiner = 0x200C;
constexpr std::uint16_t ignorableGlyph = 9;

const text::GlyphDefinitions noDefinitions;

ShapingGlyph baseGlyph(std::uint16_t glyph) {
    return {.glyph = glyph, .properties = {.glyphClass = GlyphClass::Base}};
}

ShapingGlyph markGlyph(std::uint16_t glyph) {
    return {.glyph = glyph, .properties = {.glyphClass = GlyphClass::Mark}};
}

ShapingGlyph ignorable(char32_t codePoint, bool hidden = false) {
    return {.glyph = ignorableGlyph, .codePoint = codePoint, .defaultIgnorable = true, .hidden = hidden};
}

text::GlyphMatcher matcherOf(std::uint16_t flag, Matching matching = Matching::Input) {
    return text::GlyphMatcher(noDefinitions, flag, 0, matching);
}

// matchInput from the first glyph, position i wanting later[i - 1]; the positions found, none when it fails.
std::vector<std::size_t> inputPositions(const std::vector<ShapingGlyph>& glyphs,
                                        const std::vector<std::uint16_t>& later, const text::GlyphMatcher& matcher,
                                        text::InputMatch& match, std::span<const ShapingGlyph> written = {}) {
    const auto wanted = [&](std::size_t position, const ShapingGlyph& glyph) {
        return glyph.glyph == later[position - 1];
    };
    if (!text::matchInput(glyphs, 0, later.size() + 1, wanted, matcher, written, match)) {
        return {};
    }
    return {match.positions.begin(), match.positions.begin() + std::ptrdiff_t(later.size() + 1)};
}

// Whether the next glyph after the first that the matcher does not pass over is glyph 2.
bool nextIsTwo(const std::vector<ShapingGlyph>& glyphs, const text::GlyphMatcher& matcher) {
    std::size_t at = 0;
    return text::nextMatches(glyphs, at, matcher, [](const ShapingGlyph& glyph) { return glyph.glyph == 2; });
}

} // namespace

// The input passes over a mark its flag skips and ZWJ, and ends where the glyphs end.
TEST(inputMatchPassesOverSkippedGlyphs) {
    const std::vector<ShapingGlyph> glyphs = {baseGlyph(1), markGlyph(5), ignorable(zeroWidthJoiner), baseGlyph(2)};
    text::InputMatch match;
    CHECK(inputPositions(glyphs, {2}, matcherOf(text::lookupFlag::ignoreMarks), match) ==
          (std::vector<std::size_t>{0, 3}));
    CHECK(inputPositions(glyphs, {2}, matcherOf(0), match).empty());
    CHECK(inputPositions(glyphs, {2, 2}, matcherOf(text::lookupFlag::ignoreMarks), match).empty());
}

// A glyph the flag skips is passed over even when it is the one wanted (may_skip before may_match).
TEST(skippedGlyphNeverMatches) {
    const std::vector<ShapingGlyph> glyphs = {baseGlyph(1), markGlyph(5)};
    text::InputMatch match;
    CHECK(inputPositions(glyphs, {5}, matcherOf(text::lookupFlag::ignoreMarks), match).empty());
    CHECK(inputPositions(glyphs, {5}, matcherOf(0), match) == (std::vector<std::size_t>{0, 1}));
}

// ZWNJ blocks the input but is passed over in the context (ignore_zwnj); a hidden default-ignorable blocks both.
TEST(contextPassesOverZeroWidthNonJoiner) {
    const std::vector<ShapingGlyph> nonJoiner = {baseGlyph(1), ignorable(zeroWidthNonJoiner), baseGlyph(2)};
    CHECK(!nextIsTwo(nonJoiner, matcherOf(0, Matching::Input)));
    CHECK(nextIsTwo(nonJoiner, matcherOf(0, Matching::Context)));
    const std::vector<ShapingGlyph> joiner = {baseGlyph(1), ignorable(zeroWidthJoiner), baseGlyph(2)};
    CHECK(nextIsTwo(joiner, matcherOf(0, Matching::Input)));
    CHECK(nextIsTwo(joiner, matcherOf(0, Matching::Context)));
    const std::vector<ShapingGlyph> hidden = {baseGlyph(1), ignorable(zeroWidthJoiner, true), baseGlyph(2)};
    CHECK(!nextIsTwo(hidden, matcherOf(0, Matching::Input)));
    CHECK(!nextIsTwo(hidden, matcherOf(0, Matching::Context)));
}

// Back from the end past what the matcher passes over, stopping at the first glyph it does not, the first glyph too;
// none before it.
TEST(previousMatchesStepsBack) {
    const std::vector<ShapingGlyph> glyphs = {baseGlyph(2), baseGlyph(3), ignorable(zeroWidthNonJoiner), markGlyph(5)};
    const text::GlyphMatcher matcher = matcherOf(text::lookupFlag::ignoreMarks, Matching::Context);
    std::size_t at = glyphs.size();
    const auto isThree = [](const ShapingGlyph& glyph) { return glyph.glyph == 3; };
    const auto isTwo = [](const ShapingGlyph& glyph) { return glyph.glyph == 2; };
    CHECK(text::previousMatches(glyphs, at, matcher, isThree));
    CHECK_EQUAL(at, 1u);
    CHECK(text::previousMatches(glyphs, at, matcher, isTwo));
    CHECK_EQUAL(at, 0u);
    CHECK(!text::previousMatches(glyphs, at, matcher, isTwo));
    at = glyphs.size();
    CHECK(!text::previousMatches(glyphs, at, matcher, isTwo));
}

// The first glyph counts all its components; a later one counts as componentsInLigation says, so a piece a multiple
// substitution split from a ligature's component counts none: a ligature of 3, such a piece and a base hold 4.
TEST(inputMatchCountsComponents) {
    ShapingGlyph ligature = {.glyph = 1, .properties = {.glyphClass = GlyphClass::Ligature}};
    text::setLigature(ligature, 1, 3);
    ShapingGlyph piece = baseGlyph(2);
    piece.multiplied = true;
    text::setLigatureComponent(piece, 1, 2);
    text::InputMatch match;
    CHECK(inputPositions({ligature, piece, baseGlyph(3)}, {2, 3}, matcherOf(0), match) ==
          (std::vector<std::size_t>{0, 1, 2}));
    CHECK_EQUAL(match.totalComponents, 4u);
}

// Two marks on different components of a ligature match only when the ligature, found behind them in what was
// written, is one the flag skips (harfbuzz issue 545); with no ligature of their id written, never.
TEST(inputMatchAcrossComponentsNeedsSkippedLigature) {
    ShapingGlyph first = markGlyph(5);
    text::setLigatureComponent(first, 1, 1);
    ShapingGlyph second = markGlyph(6);
    text::setLigatureComponent(second, 1, 2);
    ShapingGlyph ligature = {.glyph = 1, .properties = {.glyphClass = GlyphClass::Ligature}};
    text::setLigature(ligature, 1, 2);
    const std::vector<ShapingGlyph> written = {ligature};
    const std::uint16_t ignoreLigatures = text::lookupFlag::ignoreLigatures;
    text::InputMatch match;
    CHECK(inputPositions({first, second}, {6}, matcherOf(ignoreLigatures), match, written) ==
          (std::vector<std::size_t>{0, 1}));
    CHECK(inputPositions({first, second}, {6}, matcherOf(0), match, written).empty());
    CHECK(inputPositions({first, second}, {6}, matcherOf(ignoreLigatures), match).empty());
}
