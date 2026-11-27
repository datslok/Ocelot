#pragma once

#include <cstdint>
#include <optional>
#include <vector>

// GSUB's contextual (type 5) and chained contextual (type 6) subtables written byte by byte, for the tests of their
// reader (https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2#sequence-context-format-1 to
// #chained-sequence-context-format-3). Each table follows its header in the order its offsets are listed.
namespace test {

struct LookupRecord {
    std::uint16_t sequenceIndex = 0;
    std::uint16_t lookupIndex = 0;
};

// A rule of format 1 (glyphs) or 2 (classes): the input past its first glyph, which the Coverage matches; backtrack
// nearest glyph first, as fonts store it. inputCount as laterInput says unless given, so a test can break it. A
// context rule (not chained) given a backtrack or lookahead throws.
struct ContextRuleFields {
    std::vector<std::uint16_t> backtrack = {};
    std::vector<std::uint16_t> laterInput = {};
    std::vector<std::uint16_t> lookahead = {};
    std::vector<LookupRecord> records = {};
    std::optional<std::uint16_t> inputCount = std::nullopt;
};

// A rule set; nothing is written as a null offset.
using ContextRuleSetFields = std::optional<std::vector<ContextRuleFields>>;

// Format 1: the Coverage, then rule sets by Coverage index.
std::vector<std::uint8_t> contextFormat1(bool chained, const std::vector<std::uint8_t>& coverage,
                                         const std::vector<ContextRuleSetFields>& sets);

// Format 2: the Coverage, the ClassDefs (a context subtable writes inputClassDef alone), then rule sets by class.
struct ContextFormat2Fields {
    bool chained = true;
    std::vector<std::uint8_t> coverage = {};
    std::vector<std::uint8_t> backtrackClassDef = {};
    std::vector<std::uint8_t> inputClassDef = {};
    std::vector<std::uint8_t> lookaheadClassDef = {};
    std::vector<ContextRuleSetFields> sets = {};
};

std::vector<std::uint8_t> contextFormat2(const ContextFormat2Fields& fields);

// Format 3: a Coverage each position; an empty Coverage is written as a null offset. A context subtable given a
// backtrack or lookahead throws.
struct ContextFormat3Fields {
    bool chained = true;
    std::vector<std::vector<std::uint8_t>> backtrack = {};
    std::vector<std::vector<std::uint8_t>> input = {};
    std::vector<std::vector<std::uint8_t>> lookahead = {};
    std::vector<LookupRecord> records = {};
};

std::vector<std::uint8_t> contextFormat3(const ContextFormat3Fields& fields);

} // namespace test
