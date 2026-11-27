#include "text/substitution.h"

#include "text/cluster_merge.h"
#include "text/layout_table.h"
#include "text/ligation.h"

#include <algorithm>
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
                lookup && (lookup->type == substitutionType::single || lookup->type == substitutionType::multiple ||
                           lookup->type == substitutionType::ligature);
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

// A sequence of more than one glyph (Sequence::apply): each piece numbered as a component of the glyph unless that
// is inside a ligature already (harfbuzz issue 3069), multiplied, and of a ligature's pieces base glyphs.
void writeSequence(ShapingGlyph glyph, const Replacement& replacement, std::vector<ShapingGlyph>& written,
                   const GlyphDefinitions& definitions) {
    const bool ofLigature = glyph.properties.glyphClass == GlyphClass::Ligature;
    const GlyphClass guess = ofLigature ? GlyphClass::Base : GlyphClass::Unlisted;
    const std::uint8_t id = ligatureId(glyph);
    for (std::uint16_t component = 0; component < replacement.size(); ++component) {
        if (id == 0) {
            setLigatureComponent(glyph, 0, component);
        }
        written.push_back(substituted(glyph, replacement.glyph(component), definitions, Made::Multiplied, guess));
    }
}

// HarfBuzz's cap on a run's growth (hb_buffer_t::enter, hb-limits.hh): HB_BUFFER_MAX_LEN_FACTOR glyphs a glyph the
// run started with, at least HB_BUFFER_MAX_LEN_MIN; HarfBuzz refuses to grow past it (hb_buffer_t::enlarge).
constexpr std::size_t growthFactor = 512;
constexpr std::size_t leastGrowthCap = 65536;

// One lookup's pass over the glyphs into written (apply_forward): a glyph the lookup's flag skips is passed over
// (check_glyph_property); else the first subtable covering it puts its replacement in its place, and the pass moves
// past what it made. False when written would pass the cap, its glyphs then of no use.
bool pass(const SubstitutionLookup& lookup, std::span<const ShapingGlyph> glyphs, std::vector<ShapingGlyph>& written,
          const GlyphDefinitions& definitions, std::size_t cap) {
    written.clear();
    ClusterCarry carry;
    for (std::size_t index = 0; index < glyphs.size(); ++index) {
        ShapingGlyph glyph = glyphs[index];
        glyph.cluster = carry.clusterOf(glyph);
        const bool skipped = !lookup.mayStartAt(glyph.glyph) ||
                             definitions.skips(glyph.glyph, glyph.properties, lookup.flag(), lookup.markFilteringSet());
        const std::optional<Replacement> replacement = skipped ? std::nullopt : lookup.replacementFor(glyph.glyph);
        const std::size_t count = replacement ? replacement->size() : 1;
        if (written.size() + count > cap) {
            return false;
        }
        if (!replacement) {
            written.push_back(glyph);
            continue;
        }
        // HarfBuzz's delete_glyph left to right: its backward merge needs a cluster smaller than the last written.
        if (count == 0 && written.empty()) {
            carry.leaveOut(glyphs, index);
        }
        if (count == 1) {
            written.push_back(substituted(glyph, replacement->glyph(0), definitions));
            continue;
        }
        writeSequence(glyph, *replacement, written, definitions);
    }
    return true;
}

// A ligature lookup's pass (apply_forward): a glyph the flag skips, or that starts no ligature, is written as it is.
// It only shrinks the run, so it never meets the cap, and it changes glyphs ahead of it, merging their clusters, as
// HarfBuzz does.
void ligaturePass(const SubstitutionLookup& lookup, std::vector<ShapingGlyph>& glyphs,
                  std::vector<ShapingGlyph>& written, const GlyphDefinitions& definitions, LigatureIds& ids) {
    written.clear();
    for (std::size_t index = 0; index < glyphs.size();) {
        const ShapingGlyph& glyph = glyphs[index];
        if (lookup.mayStartAt(glyph.glyph) &&
            !definitions.skips(glyph.glyph, glyph.properties, lookup.flag(), lookup.markFilteringSet())) {
            if (const auto next = makeLigature(lookup, glyphs, index, written, definitions, ids)) {
                index = *next;
                continue;
            }
        }
        written.push_back(glyphs[index]);
        ++index;
    }
}

// The digest of the run's glyphs, which lookups that cannot apply in it are skipped by.
GlyphDigest digestOf(std::span<const ShapingGlyph> glyphs) {
    GlyphDigest digest;
    for (const ShapingGlyph& glyph : glyphs) {
        digest.add(glyph.glyph);
    }
    return digest;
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

// A lookup that would grow the run past the cap is undone and none after it runs. HarfBuzz leaves its buffer half
// written then and positions nothing (successful false); ours keeps the run as it was before that lookup, kerned.
void Substitution::apply(std::vector<ShapingGlyph>& glyphs, std::vector<ShapingGlyph>& spare,
                         const GlyphDefinitions& definitions) const {
    // No run's digest for a face without lookups (Georgia's 1.3 ns a character).
    if (lookups.empty()) {
        return;
    }
    const std::size_t cap = std::max(glyphs.size() * growthFactor, leastGrowthCap);
    // HarfBuzz's serial starts again with each run (hb_buffer_t::enter).
    LigatureIds ids;
    GlyphDigest run = digestOf(glyphs);
    for (const SubstitutionLookup& lookup : lookups) {
        if (!lookup.mayApplyIn(run)) {
            continue;
        }
        if (lookup.makesLigatures()) {
            ligaturePass(lookup, glyphs, spare, definitions, ids);
        } else if (!pass(lookup, glyphs, spare, definitions, cap)) {
            return;
        }
        std::swap(glyphs, spare);
        // Made again from the glyphs the pass wrote, where HarfBuzz adds each glyph made to the old one: as cheap as
        // the pass, and glyphs replaced no longer let lookups through.
        run = digestOf(glyphs);
    }
}

} // namespace text
