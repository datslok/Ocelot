#pragma once

#include "text/glyph_definitions.h"
#include "text/shaping_glyph.h"
#include "text/substitution_lookup.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace text {

// A ligature lookup at the glyph glyphs[index], as HarfBuzz's LigatureSubstFormat1, LigatureSet and Ligature apply:
// its subtables in order, each covering the glyph trying its set's ligatures in order, the first that matches
// writing its glyph and the glyphs passed over between its components into written; the components' clusters merged
// in glyphs, ahead of index too. The place after the ligature's last component, or nothing when none matched.
std::optional<std::size_t> makeLigature(const SubstitutionLookup& lookup, std::vector<ShapingGlyph>& glyphs,
                                        std::size_t index, std::vector<ShapingGlyph>& written,
                                        const GlyphDefinitions& definitions);

} // namespace text
