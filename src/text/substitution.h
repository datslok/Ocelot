#pragma once

#include "text/font.h"
#include "text/glyph_definitions.h"
#include "text/lookup_plan.h"
#include "text/shaping_glyph.h"
#include "text/substitution_lookup.h"

#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace text {

// A font's GSUB substitutions for one script, language and set of features: the lookups HarfBuzz's map would run
// (lookup_plan.h), of the types read so far, single and multiple; ligatures and contextual lookups are not run yet
// (ROADMAP.md, Latin shaping pieces 3c and 4). Read once per font and script; views the font file's bytes, which must
// outlive it.
class Substitution {
public:
    // A missing or broken GSUB reads as none, as HarfBuzz reads a broken table as empty; a broken lookup is dropped
    // alone (SubstitutionLookup::read).
    static Substitution read(const Font& font, std::uint32_t scriptTag, std::uint32_t languageTag,
                             std::span<const PlannedFeature> features);

    // Each lookup in turn over the whole run, in logical order, as HarfBuzz's apply_forward: a pass reads glyphs and
    // writes spare, then the two swap, so a glyph that grows into several never moves those after it. definitions are
    // GDEF's: which glyphs a lookup skips and the class a new glyph takes.
    void apply(std::vector<ShapingGlyph>& glyphs, std::vector<ShapingGlyph>& spare,
               const GlyphDefinitions& definitions) const;

    std::size_t lookupCount() const {
        return lookups.size();
    }

private:
    explicit Substitution(std::vector<SubstitutionLookup> lookups) : lookups(std::move(lookups)) {}

    std::vector<SubstitutionLookup> lookups;
};

} // namespace text
