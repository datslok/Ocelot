#pragma once

#include "context_builder.h"
#include "gsub_font.h"
#include "opened_font.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Fonts of contextual lookups written by hand, for the tests of applying them (contextual_substitution_test.cpp) and
// of the work budget (work_budget_test.cpp). Glyphs 1 to 4 are A to D, 5 is U+0301 COMBINING ACUTE ACCENT (a mark by
// its General_Category), 6 to 8 no character's.
namespace test {

inline constexpr std::uint16_t letterA = 1;
inline constexpr std::uint16_t letterB = 2;
inline constexpr std::uint16_t letterC = 3;
inline constexpr std::uint16_t letterD = 4;
inline constexpr std::uint16_t acute = 5;
inline constexpr std::uint16_t extra6 = 6;
inline constexpr std::uint16_t extra7 = 7;
inline constexpr std::uint16_t extra8 = 8;
inline constexpr char16_t acuteAccent = 0x0301;

using Glyphs = std::vector<std::uint16_t>;

// One position of a format 3 rule: the glyphs its Coverage lists.
using Position = std::vector<std::uint16_t>;

struct ContextFields {
    std::vector<Position> backtrack = {};
    std::vector<Position> input = {};
    std::vector<Position> lookahead = {};
    std::vector<LookupRecord> records = {};
};

// A chained format 3 subtable.
std::vector<std::uint8_t> contextSubtable(const ContextFields& fields);

LayoutLookup contextLookup(const ContextFields& fields, std::uint16_t flag = 0);

LayoutLookup singleLookup(const Glyphs& covered, std::int16_t delta);

// Each covered glyph to its own substitute.
LayoutLookup substitutesLookup(const Glyphs& covered, const Glyphs& substitutes);

LayoutLookup multipleLookup(std::uint16_t covered, const Glyphs& sequence);

LayoutLookup ligatureLookup(const Glyphs& components, std::uint16_t made, std::uint16_t flag = 0);

// Lookups 0 to depth - 1 each naming the next at A, lookup depth making A into B: depth nested lookups deep.
std::vector<LayoutLookup> chainOf(std::uint16_t depth);

// The feature lists only the planned lookups; the rest are reached through records.
OpenedFont contextFont(const std::vector<LayoutLookup>& lookups, const std::vector<std::uint16_t>& planned,
                       const std::string& feature = "calt");

Glyphs glyphsShaped(const OpenedFont& font, std::u16string_view run);

std::string harfBuzzDifference(const OpenedFont& font, std::u16string_view run);

} // namespace test
