#pragma once

#include "text/glyph_definitions.h"
#include "text/shaping_glyph.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace text {

// HarfBuzz matches at most HB_MAX_CONTEXT_LENGTH glyphs (match_input): a longer ligature or rule input never applies.
inline constexpr std::size_t maxContextLength = 64;

// Where each glyph of a matched input stands in the buffer's input, the first at 0 (match_positions).
using MatchPositions = std::array<std::size_t, maxContextLength>;

// HarfBuzz's two skipping iterators (iter_input, iter_context): a ligature's components and a rule's input, or a
// rule's backtrack and lookahead.
enum class Matching {
    Input,
    Context,
};

enum class MatchStep {
    Skip,
    Match,
    Fail,
};

/*
 * What a lookup's matcher makes of a glyph (matcher_t::may_skip, then may_match, as GSUB sets them with auto_zwj and
 * auto_zwnj on, as every feature Latin applies has them): a glyph the lookup's flag skips is passed over; one that
 * matches the position matches; a default-ignorable is passed over but for the hidden ones, and for ZWNJ in the
 * input; anything else fails. Feature masks are left out: every feature Ocelot applies is global.
 */
class GlyphMatcher {
public:
    GlyphMatcher(const GlyphDefinitions& definitions, std::uint16_t flag, std::uint16_t markFilteringSet,
                 Matching matching)
        : definitions(definitions), flag(flag), markFilteringSet(markFilteringSet), matching(matching) {}

    // Whether the lookup's flag skips the glyph (may_skip's SKIP_YES).
    bool skips(const ShapingGlyph& glyph) const {
        return definitions.skips(glyph.glyph, glyph.properties, flag, markFilteringSet);
    }

    // Whether a glyph that does not match is passed over rather than failing (may_skip's SKIP_MAYBE).
    bool passesOver(const ShapingGlyph& glyph) const;

    // matches(glyph) says whether it is the one the position asks for; it is not asked of a glyph the flag skips.
    template <typename Matches>
    MatchStep step(const ShapingGlyph& glyph, Matches&& matches) const {
        if (skips(glyph)) {
            return MatchStep::Skip;
        }
        if (matches(glyph)) {
            return MatchStep::Match;
        }
        return passesOver(glyph) ? MatchStep::Skip : MatchStep::Fail;
    }

private:
    const GlyphDefinitions& definitions;
    std::uint16_t flag = 0;
    std::uint16_t markFilteringSet = 0;
    Matching matching = Matching::Input;
};

// The next glyph after `at` the matcher does not pass over (skipping_iterator_t::next): true when it is the one
// matches(glyph) wants, `at` left on it; false at one that is not, or past the end.
template <typename Matches>
bool nextMatches(std::span<const ShapingGlyph> glyphs, std::size_t& at, const GlyphMatcher& matcher,
                 Matches&& matches) {
    while (at + 1 < glyphs.size()) {
        ++at;
        const MatchStep step = matcher.step(glyphs[at], matches);
        if (step != MatchStep::Skip) {
            return step == MatchStep::Match;
        }
    }
    return false;
}

// As nextMatches, back from `at` (skipping_iterator_t::prev): `at` starts one past the first glyph looked at.
template <typename Matches>
bool previousMatches(std::span<const ShapingGlyph> glyphs, std::size_t& at, const GlyphMatcher& matcher,
                     Matches&& matches) {
    while (at > 0) {
        --at;
        const MatchStep step = matcher.step(glyphs[at], matches);
        if (step != MatchStep::Skip) {
            return step == MatchStep::Match;
        }
    }
    return false;
}

// Whether a later input glyph may come from where it stands (match_input: "Ligatures cannot be formed across glyphs
// attached to different components of previous ligatures"). When the first is inside an earlier ligature, each later
// one must be inside the same component of it, unless that ligature, the last glyph written of its id that is the
// ligature itself, is one the lookup skips (harfbuzz issue 545); else a later one inside a ligature must be inside the
// first glyph's own.
class ComponentCheck {
public:
    explicit ComponentCheck(const ShapingGlyph& first)
        : firstId(ligatureId(first)), firstComponent(ligatureComponent(first)) {}

    bool allows(const ShapingGlyph& glyph, std::span<const ShapingGlyph> written, const GlyphMatcher& matcher);

private:
    enum class Base {
        NotChecked,
        MayNotSkip,
        MaySkip,
    };

    bool ligatureSkipped(std::span<const ShapingGlyph> written, const GlyphMatcher& matcher) const;

    std::uint8_t firstId = 0;
    std::uint8_t firstComponent = 0;
    Base base = Base::NotChecked;
};

// What a matched input stands for: where its glyphs are, and how many ligature components they hold together.
struct InputMatch {
    MatchPositions positions{};
    unsigned totalComponents = 0;
};

/*
 * An input of `count` glyphs matched from the glyph at `index`, which its caller has matched already (match_input):
 * each later one found past what an Input matcher passes over, matches(position, glyph) saying whether glyph is the
 * one position 1 to count - 1 asks for. False when one is not found before the input ends, may not be taken, or count
 * is past maxContextLength. written is what the pass has written, which ComponentCheck reads.
 */
template <typename Matches>
bool matchInput(std::span<const ShapingGlyph> glyphs, std::size_t index, std::size_t count, Matches&& matches,
                const GlyphMatcher& matcher, std::span<const ShapingGlyph> written, InputMatch& match) {
    if (count > maxContextLength) {
        return false;
    }
    ComponentCheck check(glyphs[index]);
    match.positions[0] = index;
    match.totalComponents = componentCount(glyphs[index]);
    std::size_t at = index;
    for (std::size_t position = 1; position < count; ++position) {
        const auto isWanted = [&](const ShapingGlyph& glyph) { return matches(position, glyph); };
        if (!nextMatches(glyphs, at, matcher, isWanted) || !check.allows(glyphs[at], written, matcher)) {
            return false;
        }
        match.positions[position] = at;
        match.totalComponents += componentsInLigation(glyphs[at]);
    }
    return true;
}

} // namespace text
