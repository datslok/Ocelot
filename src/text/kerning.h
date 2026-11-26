#pragma once

#include "text/font.h"
#include "text/glyph_definitions.h"
#include "text/pair_lookup.h"

#include <cstdint>
#include <span>
#include <vector>

namespace text {

// A font's GPOS kerning for one script: its kern feature's pair lookups, in the order they run, and GDEF's classes
// that say which glyphs each skips. Read once per font and script; views the font file's bytes, which must outlive it.
class Kerning {
public:
    // The script's lookups if GPOS lists the script, else those of DFLT, dflt or latn, the first listed, as HarfBuzz
    // picks (hb_ot_layout_table_select_script). A broken lookup is dropped alone, and lookups of other types (single
    // and contextual positioning) are not run yet (docs/research/KERNING.md). No GPOS, or a broken one, gives no
    // lookups; a broken GDEF reads as none, so no glyph is skipped: HarfBuzz reads broken tables as empty.
    static Kerning read(const Font& font, std::uint32_t scriptTag);

    // Adds each glyph's kerning to its adjustment, the glyphs in logical order; the two spans must be of one length.
    void apply(std::span<const std::uint16_t> glyphs, std::span<ValueRecord> adjustments) const;

    // How many pair lookups it runs.
    std::size_t lookupCount() const {
        return lookups.size();
    }

private:
    Kerning(std::vector<PairLookup> lookups, GlyphDefinitions definitions);

    void applyLookup(const PairLookup& lookup, std::span<const std::uint16_t> glyphs,
                     std::span<ValueRecord> adjustments) const;

    std::vector<PairLookup> lookups;
    GlyphDefinitions definitions;
};

} // namespace text
