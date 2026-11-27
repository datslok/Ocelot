#include "text/substitution.h"

#include "text/cluster_merge.h"
#include "text/layout_table.h"

#include <optional>
#include <utility>

namespace text {

namespace {

// The planned lookups, stage by stage, of the types read so far.
std::vector<SubstitutionLookup> plannedLookups(const LayoutTable& gsub, const LookupPlan& plan,
                                               std::uint16_t numGlyphs) {
    std::vector<SubstitutionLookup> lookups;
    for (const std::vector<std::uint16_t>& stage : plan.stages) {
        for (std::uint16_t index : stage) {
            const auto lookup = gsub.lookup(index);
            const bool read =
                lookup && (lookup->type == substitutionType::single || lookup->type == substitutionType::multiple);
            if (!read) {
                continue;
            }
            if (auto substitutions = SubstitutionLookup::read(*lookup, numGlyphs)) {
                lookups.push_back(std::move(*substitutions));
            }
        }
    }
    return lookups;
}

// The glyph a substitution makes, as HarfBuzz's replace_glyph and output_glyph_for_component: the old one's cluster,
// character and kind of fallback space, as HarfBuzz copies its info; substituted, so no longer a default-ignorable to
// hide; its properties GDEF's when GDEF has glyph classes, else the old one's (_set_glyph_class). HarfBuzz's guess for
// a multiple substitution of a ligature, base glyphs, matters only once ligatures are made (roadmap piece 3c).
ShapingGlyph substituted(const ShapingGlyph& old, std::uint16_t glyph, const GlyphDefinitions& definitions) {
    ShapingGlyph made = old;
    made.glyph = glyph;
    made.defaultIgnorable = false;
    if (definitions.hasGlyphClasses) {
        made.properties = definitions.propertiesOf(glyph);
    }
    return made;
}

// HarfBuzz's delete_glyph (hb-buffer.cc) left to right: at the run's start the next glyph's whole cluster takes the
// deleted one's, which changes nothing when they share it; after a glyph written, it just goes, its characters in the
// cluster before, as clusters only grow left to right (HarfBuzz's backward merge needs a smaller one).
void deleteGlyph(std::vector<ShapingGlyph>& glyphs, std::size_t index, const std::vector<ShapingGlyph>& written) {
    if (written.empty()) {
        giveClusterForward(std::span(glyphs), index);
    }
}

} // namespace

Substitution Substitution::read(const Font& font, std::uint32_t scriptTag, std::uint32_t languageTag,
                                std::span<const PlannedFeature> features) {
    const auto gsub = readGsub(font);
    if (!gsub) {
        return Substitution({});
    }
    const LookupPlan plan = planLookups(*gsub, LayoutKind::Gsub, scriptTag, languageTag, features);
    return Substitution(plannedLookups(*gsub, plan, font.maxp.numGlyphs));
}

// A glyph the lookup's flag skips is passed over (check_glyph_property); else the first subtable covering it puts its
// replacement in its place, and the pass moves past what it made.
void Substitution::apply(std::vector<ShapingGlyph>& glyphs, std::vector<ShapingGlyph>& spare,
                         const GlyphDefinitions& definitions) const {
    for (const SubstitutionLookup& lookup : lookups) {
        spare.clear();
        for (std::size_t index = 0; index < glyphs.size(); ++index) {
            const ShapingGlyph glyph = glyphs[index];
            const bool skipped =
                definitions.skips(glyph.glyph, glyph.properties, lookup.flag(), lookup.markFilteringSet());
            const std::optional<Replacement> replacement = skipped ? std::nullopt : lookup.replacementFor(glyph.glyph);
            if (!replacement) {
                spare.push_back(glyph);
                continue;
            }
            if (replacement->size() == 0) {
                deleteGlyph(glyphs, index, spare);
            }
            for (std::uint16_t component = 0; component < replacement->size(); ++component) {
                spare.push_back(substituted(glyph, replacement->glyph(component), definitions));
            }
        }
        std::swap(glyphs, spare);
    }
}

} // namespace text
