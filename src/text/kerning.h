#pragma once

#include "text/font.h"
#include "text/glyph_definitions.h"
#include "text/kern_table.h"
#include "text/pair_lookup.h"

#include <cstdint>
#include <span>
#include <vector>

namespace text {

// A glyph to kern, whether it stands for a default-ignorable character, which no pair takes as its second glyph:
// HarfBuzz's matcher skips them (may_skip in hb-ot-layout-gsubgpos.hh), so A, U+200B, V kerns as AV; and the
// properties lookups skip it by, GDEF's or its character's (GlyphDefinitions::hasGlyphClasses).
struct GlyphToKern {
    std::uint16_t glyph = 0;
    bool defaultIgnorable = false;
    GlyphProperties properties = {};
};

// A font's kerning for one script: GPOS's kern feature's pair lookups in the order they run, or else the kern table's
// subtables; and GDEF's classes that say which glyphs each skips. Read once per font and script; views the font
// file's bytes, which must outlive it.
class Kerning {
public:
    // GPOS's lookups when the script, else DFLT, dflt or latn, the first GPOS lists, as HarfBuzz picks
    // (LayoutTable::chosenScript), has a kern feature in the language's language system (an OpenType language
    // system tag, 0 for none; LayoutTable::languageSystem); the lookups as HarfBuzz orders them (lookup_plan.h). A
    // broken lookup is dropped alone, and lookups of other types (single and contextual positioning) are not run yet
    // (docs/research/KERNING.md). Else the kern table's subtables: when GPOS is missing or broken, no script is chosen,
    // or the chosen one has no kern feature, as HarfBuzz decides (hb_ot_shape_planner_t::compile); a kern feature whose
    // lookups are all broken still counts. A broken GDEF reads as none, so no glyph is skipped: HarfBuzz reads broken
    // tables as empty.
    static Kerning read(const Font& font, std::uint32_t scriptTag, std::uint32_t languageTag);

    // Adds each glyph's kerning to its adjustment, the glyphs in logical order; the two spans must be of one length.
    void apply(std::span<const GlyphToKern> glyphs, std::span<ValueRecord> adjustments) const;

    // Whether marks' advances are zeroed after kerning (zero_marks in hb_ot_shape_planner_t::compile): not when
    // kerning by a kern table that has a state machine, which HarfBuzz leaves marks to.
    bool zeroesMarks() const {
        return marksZeroed;
    }

    // Whether a mark zeroed moves back by the advance it had, staying where it was drawn
    // (adjust_mark_positioning_when_zeroing): only without GPOS to place it, and not beside cross-stream kerning.
    bool shiftsZeroedMarks() const {
        return zeroedMarksShifted;
    }

    const GlyphDefinitions& glyphDefinitions() const {
        return definitions;
    }

    // How many GPOS pair lookups it runs.
    std::size_t lookupCount() const {
        return lookups.size();
    }

    // How many kern table subtables it runs: none when it runs GPOS's lookups.
    std::size_t kernSubtableCount() const {
        return kernSubtables.size();
    }

private:
    Kerning(std::vector<PairLookup> lookups, std::vector<KernSubtable> kernSubtables, GlyphDefinitions definitions,
            bool marksZeroed, bool zeroedMarksShifted);

    std::vector<PairLookup> lookups;
    std::vector<KernSubtable> kernSubtables;
    GlyphDefinitions definitions;
    bool marksZeroed = true;
    bool zeroedMarksShifted = false;
};

} // namespace text
