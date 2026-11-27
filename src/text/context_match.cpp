#include "text/context_match.h"

#include <cstdint>
#include <span>

namespace text {

namespace {

// The lookahead from the input's last glyph forward through the input (match_lookahead), position by position in
// logical order.
bool matchLookahead(const RuleSequence& lookahead, std::span<const ShapingGlyph> glyphs, std::size_t lastInput,
                    const GlyphMatcher& matcher) {
    std::size_t at = lastInput;
    for (std::uint16_t position = 0; position < lookahead.size(); ++position) {
        const auto isWanted = [&](const ShapingGlyph& glyph) { return lookahead.matches(position, glyph.glyph); };
        if (!nextMatches(glyphs, at, matcher, isWanted)) {
            return false;
        }
    }
    return true;
}

// The backtrack back through what the pass has written (match_backtrack, which reads out_info), nearest glyph first as
// the rule stores it: it sees what this same pass has made of the glyphs behind.
bool matchBacktrack(const RuleSequence& backtrack, std::span<const ShapingGlyph> written, const GlyphMatcher& matcher) {
    std::size_t at = written.size();
    for (std::uint16_t position = 0; position < backtrack.size(); ++position) {
        const auto isWanted = [&](const ShapingGlyph& glyph) { return backtrack.matches(position, glyph.glyph); };
        if (!previousMatches(written, at, matcher, isWanted)) {
            return false;
        }
    }
    return true;
}

// The rule's input from the current glyph, which the subtable has matched as its first, matched as a ligature's
// components are (match_input).
bool matchRuleInput(const ContextRule& rule, const GlyphBuffer& buffer, const GlyphMatcher& matcher,
                    InputMatch& match) {
    const RuleSequence& laterInput = rule.laterInput();
    const auto isInput = [&](std::size_t position, const ShapingGlyph& glyph) {
        return laterInput.matches(static_cast<std::uint16_t>(position - 1), glyph.glyph);
    };
    return matchInput(buffer.inputGlyphs(), buffer.at(), rule.inputCount(), isInput, matcher, buffer.written(), match);
}

// The rule at the current glyph (chain_context_apply_lookup): input, then lookahead, then backtrack. A context rule
// has neither of the last two, so this is context_apply_lookup's matching too.
std::optional<ContextMatch> matchRule(const ContextRule& rule, const GlyphBuffer& buffer, const GlyphMatcher& input,
                                      const GlyphMatcher& context) {
    InputMatch match;
    if (!matchRuleInput(rule, buffer, input, match)) {
        return std::nullopt;
    }
    const std::size_t lastInput = match.positions[rule.inputCount() - 1];
    if (!matchLookahead(rule.lookahead(), buffer.inputGlyphs(), lastInput, context)) {
        return std::nullopt;
    }
    if (!matchBacktrack(rule.backtrack(), buffer.written(), context)) {
        return std::nullopt;
    }
    return ContextMatch{.rule = rule, .input = match, .inputEnd = lastInput + 1};
}

} // namespace

std::optional<ContextMatch> matchContext(const SubstitutionLookup& lookup, const GlyphBuffer& buffer,
                                         const GlyphDefinitions& definitions) {
    const GlyphMatcher input(definitions, lookup.flag(), lookup.markFilteringSet(), Matching::Input);
    const GlyphMatcher context(definitions, lookup.flag(), lookup.markFilteringSet(), Matching::Context);
    const std::uint16_t glyph = buffer.current().glyph;
    for (const ContextSubtable& subtable : lookup.contextSubtables()) {
        const std::optional<ContextRuleSet> rules = subtable.rulesFor(glyph);
        if (!rules) {
            continue;
        }
        for (std::uint16_t index = 0; index < rules->size(); ++index) {
            std::optional<ContextMatch> match = matchRule(rules->rule(index), buffer, input, context);
            if (match) {
                return match;
            }
        }
    }
    return std::nullopt;
}

} // namespace text
