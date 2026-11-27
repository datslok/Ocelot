#pragma once

#include "text/glyph_definitions.h"
#include "text/shaping_glyph.h"
#include "text/substitution_lookup.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace text {

// HarfBuzz's ligature ids (_hb_allocate_lig_id, hb_buffer_t::next_serial): a run's 8-bit serial counted up, its low
// three bits taken, a serial whose bits are 0 passed over: 1 to 7, again and again. next_serial also passes over a
// serial of 0 when it wraps, which those bits pass over anyway.
class LigatureIds {
public:
    std::uint8_t next() {
        ++serial;
        const auto id = static_cast<std::uint8_t>(serial & 0x07);
        return id != 0 ? id : next();
    }

private:
    std::uint8_t serial = 0;
};

// A ligature lookup at the glyph glyphs[index], as HarfBuzz's LigatureSubstFormat1, LigatureSet and Ligature apply:
// its subtables in order, each covering the glyph trying its set's ligatures in order, the first that matches
// writing its glyph and the glyphs passed over between its components into written; the components' clusters merged
// in glyphs, ahead of index too, and the marks after it renumbered. ids gives a ligature its id; one a run. The place
// after the ligature's last component, or nothing when none matched.
std::optional<std::size_t> makeLigature(const SubstitutionLookup& lookup, std::vector<ShapingGlyph>& glyphs,
                                        std::size_t index, std::vector<ShapingGlyph>& written,
                                        const GlyphDefinitions& definitions, LigatureIds& ids);

} // namespace text
