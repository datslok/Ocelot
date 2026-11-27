#pragma once

#include "text/glyph_buffer.h"
#include "text/glyph_definitions.h"
#include "text/ligation.h"
#include "text/substitution_lookup.h"

#include <cstddef>

namespace text {

class Substitution;

// HarfBuzz nests lookups at most this deep (HB_MAX_NESTING_LEVEL); a record past it stops shaping.
inline constexpr unsigned maxNestingLevel = 64;

// What applying lookups to a run shares (HarfBuzz's hb_ot_apply_context_t): GDEF's parts, the run's ligature ids,
// the cap on its growth, the lookups records name (none when null), how much deeper they may nest, and whether it
// has stopped (successful false), every lookup after then left unrun.
struct ApplyContext {
    const GlyphDefinitions& definitions;
    LigatureIds& ids;
    std::size_t cap = 0;
    const Substitution* nested = nullptr;
    unsigned nestingLeft = maxNestingLevel;
    bool stopped = false;
};

// The lookup applied once at the buffer's current glyph (hb_ot_lookup_accelerator_t::apply): its subtables in order,
// the first that applies writing what it makes and moving the pass past what it read. False, the buffer untouched,
// when none applies, or when what it makes would pass the cap, which stops the context. The glyph's own properties
// are not checked against the lookup's flag: its pass does that, a contextual rule naming it does not.
bool applyAt(const SubstitutionLookup& lookup, GlyphBuffer& buffer, ApplyContext& context);

// One lookup's pass over the buffer (apply_string, apply_forward): at each glyph its digest may hold and its flag
// does not skip (check_glyph_property), applyAt; else the glyph is written as it is. It stops where the context
// stops, even after a lookup that applied (a contextual one whose nested lookup passed a limit or the budget).
void pass(const SubstitutionLookup& lookup, GlyphBuffer& buffer, ApplyContext& context);

} // namespace text
