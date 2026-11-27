#pragma once

#include "text/font.h"
#include "text/glyph_buffer.h"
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
// (lookup_plan.h), of the types read (substitution_lookup.h), and every lookup a contextual one among them names,
// nested ones included; contextual lookups are read but not run yet (ROADMAP.md, Latin shaping piece 4). Read once per
// font and script; views the font file's bytes, which must outlive it.
class Substitution {
public:
    // A missing or broken GSUB reads as none, as HarfBuzz reads a broken table as empty; a broken lookup is dropped
    // alone (SubstitutionLookup::read).
    static Substitution read(const Font& font, std::uint32_t scriptTag, std::uint32_t languageTag,
                             std::span<const PlannedFeature> features);

    // Each lookup in turn over the buffer's whole run, in logical order, as HarfBuzz's apply_forward: a pass reads
    // the input and writes the output, which then becomes the glyphs, so a glyph that grows into several never moves
    // those after it. definitions are GDEF's: which glyphs a lookup skips and the class a new glyph takes.
    void apply(GlyphBuffer& buffer, const GlyphDefinitions& definitions) const;

    // How many lookups it runs: the plan's that were read.
    std::size_t lookupCount() const {
        return planned.size();
    }

    // The GSUB lookup of the index, when read: planned or named by a record of one read, of a type read, not broken;
    // else nullptr.
    const SubstitutionLookup* lookup(std::uint16_t index) const;

    // The lookups read, and the slot in them of each of GSUB's lookups (noSlot when not read): two bytes a lookup the
    // font lists, so a record finds its lookup without a search.
    struct ReadLookups {
        std::vector<SubstitutionLookup> lookups;
        std::vector<std::uint16_t> slots;
    };

private:
    Substitution(ReadLookups read, std::vector<std::uint16_t> planned);

    std::vector<SubstitutionLookup> lookups;
    std::vector<std::uint16_t> slots;
    // The slots of the lookups it runs, in order.
    std::vector<std::uint16_t> planned;
};

// A lookup not read; LookupList counts at most 65535, so no lookup's slot is this.
constexpr std::uint16_t noSlot = 0xFFFF;

} // namespace text
