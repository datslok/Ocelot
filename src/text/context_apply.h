#pragma once

#include "text/glyph_buffer.h"
#include "text/substitution_lookup.h"
#include "text/substitution_pass.h"

namespace text {

/*
 * A contextual lookup applied at the buffer's current glyph (ContextFormat1 to 3, ChainContextFormat1 to 3): the
 * first rule that matches there (matchContext) has its records applied in their order (apply_lookup), and the pass
 * moves past its input. True when a rule matched, even one whose records did nothing, as in HarfBuzz; false, the
 * buffer untouched, when none did.
 */
bool applyContextual(const SubstitutionLookup& lookup, GlyphBuffer& buffer, ApplyContext& context);

} // namespace text
