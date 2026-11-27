#pragma once

#include "text/context_subtable.h"
#include "text/glyph_buffer.h"
#include "text/glyph_definitions.h"
#include "text/glyph_matcher.h"
#include "text/substitution_lookup.h"

#include <cstddef>
#include <optional>

namespace text {

// A rule matched at the buffer's current glyph: the rule, where its input's glyphs stand in the buffer's input, and
// the place after its last one, which the pass moves to once the rule's records are applied.
struct ContextMatch {
    ContextRule rule;
    InputMatch input;
    std::size_t inputEnd = 0;
};

/*
 * A contextual lookup matched at the buffer's current glyph, which the pass has found its flag does not skip, as
 * HarfBuzz's ContextFormat1 to 3 and ChainContextFormat1 to 3 apply through RuleSet and Rule: its subtables in order,
 * each covering the glyph trying its rules "ordered by preference"; the first rule whose input, then lookahead, then
 * backtrack match wins (chain_context_apply_lookup). Nothing when none does. The buffer is left as it is.
 */
std::optional<ContextMatch> matchContext(const SubstitutionLookup& lookup, const GlyphBuffer& buffer,
                                         const GlyphDefinitions& definitions);

} // namespace text
