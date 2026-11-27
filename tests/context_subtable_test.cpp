#include "context_builder.h"
#include "font_builder.h"
#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/context_subtable.h"
#include "text/font.h"
#include "text/layout_table.h"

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

// Contextual and chained contextual subtables read: each format's rules, sequences and records, the rule set a glyph
// picks, every lookup the records name, each broken subtable refused; DejaVu Sans's against what fontTools reads.

namespace {

using test::ContextRuleFields;
using test::coverageFormat1;
using test::LookupRecord;

constexpr bool chained = true;
constexpr bool context = false;

text::ContextSubtable read(const std::vector<std::uint8_t>& bytes, bool isChained) {
    auto subtable = text::ContextSubtable::read(base::ByteView(bytes), isChained);
    REQUIRE(subtable.has_value());
    return *subtable;
}

std::string_view refusalOf(const std::vector<std::uint8_t>& bytes, bool isChained) {
    const auto subtable = text::ContextSubtable::read(base::ByteView(bytes), isChained);
    return subtable ? "read" : text::nameOf(subtable.error());
}

text::ContextRuleSet rulesFor(const text::ContextSubtable& subtable, std::uint16_t glyph) {
    const std::optional<text::ContextRuleSet> rules = subtable.rulesFor(glyph);
    REQUIRE(rules.has_value());
    return *rules;
}

// The glyphs of 0 to 9 the position matches.
std::vector<std::uint16_t> matchedAt(const text::RuleSequence& sequence, std::uint16_t index) {
    std::vector<std::uint16_t> glyphs;
    for (std::uint16_t glyph = 0; glyph < 10; ++glyph) {
        if (sequence.matches(index, glyph)) {
            glyphs.push_back(glyph);
        }
    }
    return glyphs;
}

std::vector<std::pair<std::uint16_t, std::uint16_t>> recordsOf(const text::ContextRule& rule) {
    std::vector<std::pair<std::uint16_t, std::uint16_t>> records;
    for (std::uint16_t index = 0; index < rule.recordCount(); ++index) {
        records.emplace_back(rule.record(index).sequenceIndex, rule.record(index).lookupIndex);
    }
    return records;
}

using Records = std::vector<std::pair<std::uint16_t, std::uint16_t>>;
using Glyphs = std::vector<std::uint16_t>;

// A chained format 1 subtable covering glyph 1 and 2: 1's rules [B 3 | 1 4 | 5 6] then [1 alone], 2's set null.
std::vector<std::uint8_t> chainedFormat1() {
    return test::contextFormat1(chained, coverageFormat1({1, 2}),
                                {std::vector<ContextRuleFields>{
                                     {.backtrack = {3, 7},
                                      .laterInput = {4},
                                      .lookahead = {5, 6},
                                      .records = {{.sequenceIndex = 1, .lookupIndex = 9}}},
                                     {.records = {{.sequenceIndex = 0, .lookupIndex = 8}}},
                                 },
                                 std::nullopt});
}

// Classes: glyphs 1 and 3 are class 1, 2 class 2; backtrack's glyph 5 class 1, lookahead's glyph 6 class 3.
test::ContextFormat2Fields chainedFormat2() {
    return {
        .chained = true,
        .coverage = coverageFormat1({1, 2}),
        .backtrackClassDef = test::classDefFormat1(5, {1}),
        .inputClassDef = test::classDefFormat1(1, {1, 2, 1}),
        .lookaheadClassDef = test::classDefFormat1(6, {3}),
        .sets = {std::nullopt, std::vector<ContextRuleFields>{{.backtrack = {1},
                                                               .laterInput = {2},
                                                               .lookahead = {3},
                                                               .records = {{.sequenceIndex = 0, .lookupIndex = 4}}}}},
    };
}

test::ContextFormat3Fields chainedFormat3() {
    return {
        .chained = true,
        .backtrack = {coverageFormat1({4})},
        .input = {coverageFormat1({1, 2}), coverageFormat1({3})},
        .lookahead = {coverageFormat1({5}), coverageFormat1({6, 7})},
        .records = {{.sequenceIndex = 1, .lookupIndex = 2}, {.sequenceIndex = 0, .lookupIndex = 3}},
    };
}

} // namespace

// Format 1 picks the rule set by Coverage index; its rules hold glyphs, backtrack nearest first as stored, in the
// order given; a null set holds none (#chained-sequence-context-format-1).
TEST(chainedFormat1ReadsRules) {
    const text::ContextSubtable subtable = read(chainedFormat1(), chained);
    const text::ContextRuleSet rules = rulesFor(subtable, 1);
    REQUIRE_EQUAL(rules.size(), 2);
    const text::ContextRule first = rules.rule(0);
    CHECK_EQUAL(first.inputCount(), 2);
    CHECK_EQUAL(first.backtrack().size(), 2);
    CHECK(matchedAt(first.backtrack(), 0) == Glyphs{3});
    CHECK(matchedAt(first.backtrack(), 1) == Glyphs{7});
    CHECK(matchedAt(first.laterInput(), 0) == Glyphs{4});
    CHECK_EQUAL(first.lookahead().size(), 2);
    CHECK(matchedAt(first.lookahead(), 1) == Glyphs{6});
    CHECK(recordsOf(first) == (Records{{1, 9}}));
    const text::ContextRule second = rules.rule(1);
    CHECK_EQUAL(second.inputCount(), 1);
    CHECK_EQUAL(second.backtrack().size(), 0);
    CHECK_EQUAL(second.lookahead().size(), 0);
    CHECK(recordsOf(second) == (Records{{0, 8}}));
    CHECK_EQUAL(rulesFor(subtable, 2).size(), 0);
    CHECK(!subtable.rulesFor(3).has_value());
}

// A context subtable's rules have the input and records alone (#sequence-context-format-1).
TEST(contextFormat1ReadsRules) {
    const auto bytes = test::contextFormat1(
        context, coverageFormat1({2}),
        {std::vector<ContextRuleFields>{{.laterInput = {3, 4}, .records = {{.sequenceIndex = 2, .lookupIndex = 1}}}}});
    const text::ContextRule rule = rulesFor(read(bytes, context), 2).rule(0);
    CHECK_EQUAL(rule.inputCount(), 3);
    CHECK(matchedAt(rule.laterInput(), 0) == Glyphs{3});
    CHECK(matchedAt(rule.laterInput(), 1) == Glyphs{4});
    CHECK_EQUAL(rule.backtrack().size(), 0);
    CHECK_EQUAL(rule.lookahead().size(), 0);
    CHECK(recordsOf(rule) == (Records{{2, 1}}));
}

// Format 2 picks the set by the glyph's input class, once the Coverage covers it; each sequence matches by its own
// ClassDef (#chained-sequence-context-format-2).
TEST(chainedFormat2MatchesByEachClassDef) {
    const text::ContextSubtable subtable = read(test::contextFormat2(chainedFormat2()), chained);
    const text::ContextRule rule = rulesFor(subtable, 1).rule(0);
    // Backtrack class 1 is glyph 5 by its ClassDef, not the input's 1 and 3.
    CHECK(matchedAt(rule.backtrack(), 0) == Glyphs{5});
    CHECK(matchedAt(rule.laterInput(), 0) == Glyphs{2});
    CHECK(matchedAt(rule.lookahead(), 0) == Glyphs{6});
    CHECK(recordsOf(rule) == (Records{{0, 4}}));
    // Class 2 has no set: past the two sets, none.
    CHECK_EQUAL(rulesFor(subtable, 2).size(), 0);
    // Glyph 3 is class 1 but not covered.
    CHECK(!subtable.rulesFor(3).has_value());
}

// Class 0 is every glyph a ClassDef does not list: here the null set of class 0 is the covered glyph 4's.
TEST(format2ClassZeroIsUnlisted) {
    test::ContextFormat2Fields fields = chainedFormat2();
    fields.coverage = coverageFormat1({1, 4});
    fields.sets[0] = std::vector<ContextRuleFields>{{.lookahead = {0}}};
    const text::ContextSubtable subtable = read(test::contextFormat2(fields), chained);
    const text::ContextRule rule = rulesFor(subtable, 4).rule(0);
    CHECK(matchedAt(rule.lookahead(), 0) == (Glyphs{0, 1, 2, 3, 4, 5, 7, 8, 9}));
}

// A context subtable's one ClassDef serves the input and its classes (#sequence-context-format-2).
TEST(contextFormat2ReadsRules) {
    const auto bytes = test::contextFormat2({
        .chained = false,
        .coverage = coverageFormat1({1}),
        .inputClassDef = test::classDefFormat1(1, {1, 2, 2}),
        .sets = {std::nullopt, std::vector<ContextRuleFields>{{.laterInput = {2}}}},
    });
    const text::ContextRule rule = rulesFor(read(bytes, context), 1).rule(0);
    CHECK(matchedAt(rule.laterInput(), 0) == (Glyphs{2, 3}));
    CHECK_EQUAL(rule.recordCount(), 0);
}

// Format 3 is one rule of a Coverage a position, the first input Coverage the subtable's
// (#chained-sequence-context-format-3).
TEST(chainedFormat3ReadsCoverages) {
    const text::ContextSubtable subtable = read(test::contextFormat3(chainedFormat3()), chained);
    const text::ContextRuleSet rules = rulesFor(subtable, 2);
    REQUIRE_EQUAL(rules.size(), 1);
    const text::ContextRule rule = rules.rule(0);
    CHECK_EQUAL(rule.inputCount(), 2);
    CHECK(matchedAt(rule.backtrack(), 0) == Glyphs{4});
    CHECK(matchedAt(rule.laterInput(), 0) == Glyphs{3});
    CHECK(matchedAt(rule.lookahead(), 0) == Glyphs{5});
    CHECK(matchedAt(rule.lookahead(), 1) == (Glyphs{6, 7}));
    CHECK(recordsOf(rule) == (Records{{1, 2}, {0, 3}}));
    CHECK(!subtable.rulesFor(4).has_value());
    CHECK(subtable.coveredGlyphs().mayHave(1));
}

TEST(contextFormat3ReadsCoverages) {
    const auto bytes = test::contextFormat3({
        .chained = false,
        .input = {coverageFormat1({1}), coverageFormat1({2, 3})},
        .records = {{.sequenceIndex = 1, .lookupIndex = 0}},
    });
    const text::ContextRule rule = rulesFor(read(bytes, context), 1).rule(0);
    CHECK(matchedAt(rule.laterInput(), 0) == (Glyphs{2, 3}));
    CHECK(recordsOf(rule) == (Records{{1, 0}}));
}

// A record past the input or naming a lookup no font has is kept, to do nothing when applied, as in HarfBuzz; the
// rule still matches, so it still wins over later rules.
TEST(contextRecordsPastWhatTheyNameKept) {
    const auto bytes = test::contextFormat1(
        chained, coverageFormat1({1}),
        {std::vector<ContextRuleFields>{{.records = {{.sequenceIndex = 7, .lookupIndex = 0xFFFF}}}}});
    CHECK(recordsOf(rulesFor(read(bytes, chained), 1).rule(0)) == (Records{{7, 0xFFFF}}));
}

// Every record's lookup, rule by rule and set by set, format 3's too; a null set adds none.
TEST(contextLookupIndicesAppended) {
    std::vector<std::uint16_t> indices = {100};
    read(chainedFormat1(), chained).appendLookupIndices(indices);
    CHECK(indices == (std::vector<std::uint16_t>{100, 9, 8}));
    indices.clear();
    read(test::contextFormat3(chainedFormat3()), chained).appendLookupIndices(indices);
    CHECK(indices == (std::vector<std::uint16_t>{2, 3}));
}

TEST(ruleSequencePastItsEndThrows) {
    const text::ContextRule rule = rulesFor(read(chainedFormat1(), chained), 1).rule(1);
    bool threw = false;
    try {
        rule.laterInput().matches(0, 1);
    } catch (const std::out_of_range&) {
        threw = true;
    }
    CHECK(threw);
}

// Each broken part refuses the subtable: an unknown format, format 1's set count off its Coverage, a null rule, an
// input of no glyphs in each format, a null Coverage or ClassDef, which the spec gives no null.
TEST(brokenContextSubtablesRefused) {
    CHECK_EQUAL(refusalOf({0, 4, 0, 0}, chained), "BadLookup");
    CHECK_EQUAL(refusalOf({0, 1}, chained), "BadLookup");
    CHECK_EQUAL(refusalOf({}, chained), "BadLookup");
    CHECK_EQUAL(refusalOf(test::contextFormat1(chained, coverageFormat1({1, 2}), {std::nullopt}), chained),
                "BadLookup");
    std::vector<std::uint8_t> nullRule = chainedFormat1();
    // The first set's first rule offset: the set starts at its header offset, its rule offsets after its count.
    const std::uint16_t setAt = static_cast<std::uint16_t>(nullRule[6] << 8 | nullRule[7]);
    nullRule[setAt + 2] = 0;
    nullRule[setAt + 3] = 0;
    CHECK_EQUAL(refusalOf(nullRule, chained), "BadLookup");
    const auto noInput = [](bool isChained) {
        return test::contextFormat1(isChained, coverageFormat1({1}),
                                    {std::vector<ContextRuleFields>{{.inputCount = 0}}});
    };
    CHECK_EQUAL(refusalOf(noInput(chained), chained), "BadLookup");
    CHECK_EQUAL(refusalOf(noInput(context), context), "BadLookup");
    test::ContextFormat2Fields noClassDef = chainedFormat2();
    noClassDef.lookaheadClassDef = {};
    CHECK_EQUAL(refusalOf(test::contextFormat2(noClassDef), chained), "BadLookup");
    test::ContextFormat2Fields brokenClassDef = chainedFormat2();
    brokenClassDef.inputClassDef = {0, 9, 0, 0};
    CHECK_EQUAL(refusalOf(test::contextFormat2(brokenClassDef), chained), "BadClassDef");
    test::ContextFormat3Fields nullCoverage = chainedFormat3();
    nullCoverage.lookahead[1] = {};
    CHECK_EQUAL(refusalOf(test::contextFormat3(nullCoverage), chained), "BadLookup");
    test::ContextFormat3Fields noInputCoverage = chainedFormat3();
    noInputCoverage.input = {};
    CHECK_EQUAL(refusalOf(test::contextFormat3(noInputCoverage), chained), "BadLookup");
    CHECK_EQUAL(refusalOf(test::contextFormat3({.chained = false, .records = {}}), context), "BadLookup");
}

// Cut anywhere, each format is refused (BadLookup, or a Coverage's own error), never read past its bytes (rule 9).
TEST(cutContextSubtablesRefused) {
    const std::vector<std::pair<std::vector<std::uint8_t>, bool>> subtables = {
        {chainedFormat1(), chained},
        {test::contextFormat2(chainedFormat2()), chained},
        {test::contextFormat3(chainedFormat3()), chained},
        {test::contextFormat3({.chained = false, .input = {coverageFormat1({1})}, .records = {{}}}), context},
    };
    for (const auto& [bytes, isChained] : subtables) {
        REQUIRE_EQUAL(refusalOf(bytes, isChained), "read");
        for (std::size_t size = 0; size < bytes.size(); ++size) {
            const std::vector<std::uint8_t> cut(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(size));
            CHECK(refusalOf(cut, isChained) != "read");
        }
    }
}

namespace {

// The ClassDef a dumped sequence matches by: a context subtable's one is the input's.
std::uint16_t dumpedClass(const std::map<std::uint16_t, std::uint16_t>& classes, std::uint16_t glyph) {
    const auto found = classes.find(glyph);
    return found == classes.end() ? 0 : found->second;
}

// Where the sequence first differs from the dumped values over every glyph of the font, "" when it does not.
std::string sequenceDifference(const text::RuleSequence& sequence, const std::vector<std::uint16_t>& values,
                               std::uint16_t format, const std::map<std::uint16_t, std::uint16_t>& classes,
                               std::uint16_t numGlyphs) {
    if (sequence.size() != values.size()) {
        return std::format("{} positions, fontTools {}", sequence.size(), values.size());
    }
    for (std::uint16_t index = 0; index < sequence.size(); ++index) {
        for (std::uint32_t glyph = 0; glyph < numGlyphs; ++glyph) {
            const auto glyphId = static_cast<std::uint16_t>(glyph);
            const bool expected =
                format == 1 ? glyphId == values[index] : dumpedClass(classes, glyphId) == values[index];
            if (sequence.matches(index, glyphId) != expected) {
                return std::format("position {} glyph {}", index, glyph);
            }
        }
    }
    return "";
}

std::string ruleDifference(const text::ContextRule& rule, const test::DumpedContextRule& dumped,
                           const test::DumpedContextSubtable& subtable, std::uint16_t numGlyphs) {
    const bool isChained = subtable.type == 6;
    const auto& backtrackClasses = isChained ? subtable.backtrackClasses : subtable.inputClasses;
    const auto& lookaheadClasses = isChained ? subtable.lookaheadClasses : subtable.inputClasses;
    const std::string sequences[] = {
        sequenceDifference(rule.backtrack(), dumped.backtrack, subtable.format, backtrackClasses, numGlyphs),
        sequenceDifference(rule.laterInput(), dumped.laterInput, subtable.format, subtable.inputClasses, numGlyphs),
        sequenceDifference(rule.lookahead(), dumped.lookahead, subtable.format, lookaheadClasses, numGlyphs),
    };
    const std::string_view names[] = {"backtrack", "input", "lookahead"};
    for (std::size_t index = 0; index < 3; ++index) {
        if (!sequences[index].empty()) {
            return std::string(names[index]) + " " + sequences[index];
        }
    }
    return recordsOf(rule) == dumped.records ? "" : "records";
}

// The set fontTools says the covered glyph picks: format 1's by Coverage index, format 2's by input class.
const std::vector<test::DumpedContextRule>* dumpedSetFor(const test::DumpedContextSubtable& subtable,
                                                         std::size_t coverageIndex) {
    const std::uint16_t glyph = subtable.covered[coverageIndex];
    const std::size_t set = subtable.format == 1 ? coverageIndex : dumpedClass(subtable.inputClasses, glyph);
    static const std::vector<test::DumpedContextRule> none;
    return set < subtable.sets.size() ? &subtable.sets[set] : &none;
}

} // namespace

// Every contextual subtable of DejaVu Sans's GSUB (13, all chained format 2), each covered glyph's rules matching
// what fontTools reads at every position for every glyph, and their records.
TEST(dejaVuContextSubtablesMatchFontTools) {
    const std::vector<std::uint8_t> bytes = test::readFontBytes(test::dejaVuSans);
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    const auto gsub = text::readGsub(*font);
    REQUIRE(gsub.has_value());
    const test::FontDump dump = test::readFontDump(test::dejaVuSans);
    REQUIRE_EQUAL(dump.contextSubtables().size(), 13);
    for (const auto& [key, dumped] : dump.contextSubtables()) {
        const auto lookup = gsub->lookup(key.first);
        REQUIRE(lookup.has_value());
        REQUIRE_EQUAL(lookup->type, dumped.type);
        const auto subtable = text::ContextSubtable::read(lookup->subtables.at(key.second), dumped.type == 6);
        REQUIRE(subtable.has_value());
        // A set many glyphs pick is matched against every glyph once; after, its sizes and records alone.
        std::set<const std::vector<test::DumpedContextRule>*> checkedSets;
        for (std::size_t index = 0; index < dumped.covered.size(); ++index) {
            const std::uint16_t glyph = dumped.covered[index];
            const std::optional<text::ContextRuleSet> rules = subtable->rulesFor(glyph);
            const std::vector<test::DumpedContextRule>& expected = *dumpedSetFor(dumped, index);
            REQUIRE(rules.has_value());
            REQUIRE_EQUAL(rules->size(), expected.size());
            const bool firstTime = checkedSets.insert(&expected).second;
            const std::uint16_t glyphsChecked = firstTime ? font->maxp.numGlyphs : 0;
            for (std::uint16_t rule = 0; rule < rules->size(); ++rule) {
                const std::string difference = ruleDifference(rules->rule(rule), expected[rule], dumped, glyphsChecked);
                CHECK_EQUAL(
                    std::format("lookup {} subtable {} glyph {} rule {}: {}", key.first, key.second, glyph, rule,
                                difference),
                    std::format("lookup {} subtable {} glyph {} rule {}: ", key.first, key.second, glyph, rule));
            }
        }
    }
}
