#include "text/substitution.h"

#include "text/cluster_merge.h"
#include "text/layout_table.h"
#include "text/ligation.h"

#include <algorithm>
#include <optional>
#include <span>
#include <utility>

namespace text {

namespace {

// The planned lookups, then every lookup the contextual ones among them name, and those theirs: each read once, off a
// work list, so a lookup naming itself, or a ring of them, ends; HarfBuzz's nesting limit bounds applying them (piece
// 4d). A lookup of a type not read, broken (dropped alone) or past the list keeps no slot, and a record naming it
// then does nothing, as in HarfBuzz.
Substitution::ReadLookups readReachable(const LayoutTable& gsub, const LookupPlan& plan, std::uint16_t numGlyphs) {
    Substitution::ReadLookups read{.lookups = {}, .slots = std::vector<std::uint16_t>(gsub.lookupCount(), noSlot)};
    std::vector<bool> seen(gsub.lookupCount());
    std::vector<std::uint16_t> work;
    for (const std::vector<std::uint16_t>& stage : plan.stages) {
        work.insert(work.end(), stage.begin(), stage.end());
    }
    while (!work.empty()) {
        const std::uint16_t index = work.back();
        work.pop_back();
        if (index >= gsub.lookupCount() || seen[index]) {
            continue;
        }
        seen[index] = true;
        const auto lookup = gsub.lookup(index);
        if (!lookup || !isReadSubstitutionType(lookup->type)) {
            continue;
        }
        auto substitution = SubstitutionLookup::read(*lookup, numGlyphs);
        if (!substitution) {
            continue;
        }
        substitution->appendLookupIndices(work);
        read.slots[index] = static_cast<std::uint16_t>(read.lookups.size());
        read.lookups.push_back(std::move(*substitution));
    }
    return read;
}

// The slots of the plan's lookups that were read, stage by stage, in the order they run.
std::vector<std::uint16_t> plannedSlots(const LookupPlan& plan, const std::vector<std::uint16_t>& slots) {
    std::vector<std::uint16_t> planned;
    for (const std::vector<std::uint16_t>& stage : plan.stages) {
        for (std::uint16_t index : stage) {
            if (index < slots.size() && slots[index] != noSlot) {
                planned.push_back(slots[index]);
            }
        }
    }
    return planned;
}

// A sequence of more than one glyph (Sequence::apply): each piece numbered as a component of the glyph unless that
// is inside a ligature already (harfbuzz issue 3069), multiplied, and of a ligature's pieces base glyphs.
void writeSequence(ShapingGlyph glyph, const Replacement& replacement, GlyphBuffer& buffer,
                   const GlyphDefinitions& definitions) {
    const bool ofLigature = glyph.properties.glyphClass == GlyphClass::Ligature;
    const GlyphClass guess = ofLigature ? GlyphClass::Base : GlyphClass::Unlisted;
    const std::uint8_t id = ligatureId(glyph);
    for (std::uint16_t component = 0; component < replacement.size(); ++component) {
        if (id == 0) {
            setLigatureComponent(glyph, 0, component);
        }
        buffer.write(substituted(glyph, replacement.glyph(component), definitions, Made::Multiplied, guess));
    }
}

// HarfBuzz's cap on a run's growth (hb_buffer_t::enter, hb-limits.hh): HB_BUFFER_MAX_LEN_FACTOR glyphs a glyph the
// run started with, at least HB_BUFFER_MAX_LEN_MIN; HarfBuzz refuses to grow past it (hb_buffer_t::enlarge).
constexpr std::size_t growthFactor = 512;
constexpr std::size_t leastGrowthCap = 65536;

// One lookup's pass over the buffer (apply_forward): a glyph the lookup's flag skips is passed over
// (check_glyph_property); else the first subtable covering it puts its replacement in its place, and the pass moves
// past what it made. False when the output would pass the cap, its glyphs then of no use; the input is never written,
// so it stays as it was.
bool pass(const SubstitutionLookup& lookup, GlyphBuffer& buffer, const GlyphDefinitions& definitions, std::size_t cap) {
    buffer.startPass();
    ClusterCarry carry;
    const std::span<const ShapingGlyph> glyphs = buffer.inputGlyphs();
    for (std::size_t index = 0; index < glyphs.size(); ++index) {
        ShapingGlyph glyph = glyphs[index];
        glyph.cluster = carry.clusterOf(glyph);
        const bool skipped = !lookup.mayStartAt(glyph.glyph) ||
                             definitions.skips(glyph.glyph, glyph.properties, lookup.flag(), lookup.markFilteringSet());
        const std::optional<Replacement> replacement = skipped ? std::nullopt : lookup.replacementFor(glyph.glyph);
        const std::size_t count = replacement ? replacement->size() : 1;
        if (buffer.writtenCount() + count > cap) {
            return false;
        }
        buffer.skipTo(index + 1);
        if (!replacement) {
            buffer.write(glyph);
            continue;
        }
        // HarfBuzz's delete_glyph left to right: its backward merge needs a cluster smaller than the last written.
        if (count == 0 && buffer.writtenCount() == 0) {
            carry.leaveOut(glyphs, index);
        }
        if (count == 1) {
            buffer.write(substituted(glyph, replacement->glyph(0), definitions));
            continue;
        }
        writeSequence(glyph, *replacement, buffer, definitions);
    }
    return true;
}

// A ligature lookup's pass (apply_forward): a glyph the flag skips, or that starts no ligature, is written as it is.
// It only shrinks the run, so it never meets the cap, and it changes glyphs ahead of it, merging their clusters, as
// HarfBuzz does.
void ligaturePass(const SubstitutionLookup& lookup, GlyphBuffer& buffer, const GlyphDefinitions& definitions,
                  LigatureIds& ids) {
    buffer.startPass();
    while (!buffer.atEnd()) {
        const ShapingGlyph& glyph = buffer.current();
        const bool mayStart =
            lookup.mayStartAt(glyph.glyph) &&
            !definitions.skips(glyph.glyph, glyph.properties, lookup.flag(), lookup.markFilteringSet());
        if (mayStart && makeLigature(lookup, buffer, definitions, ids)) {
            continue;
        }
        buffer.copyCurrent();
    }
}

} // namespace

Substitution Substitution::read(const Font& font, std::uint32_t scriptTag, std::uint32_t languageTag,
                                std::span<const PlannedFeature> features) {
    const auto gsub = readGsub(font);
    if (!gsub) {
        return Substitution({}, {});
    }
    const LookupPlan plan = planLookups(*gsub, LayoutKind::Gsub, scriptTag, languageTag, features);
    ReadLookups read = readReachable(*gsub, plan, font.maxp.numGlyphs);
    std::vector<std::uint16_t> planned = plannedSlots(plan, read.slots);
    return Substitution(std::move(read), std::move(planned));
}

Substitution::Substitution(ReadLookups read, std::vector<std::uint16_t> planned)
    : lookups(std::move(read.lookups)), slots(std::move(read.slots)), planned(std::move(planned)) {}

const SubstitutionLookup* Substitution::lookup(std::uint16_t index) const {
    if (index >= slots.size() || slots[index] == noSlot) {
        return nullptr;
    }
    return &lookups[slots[index]];
}

// A lookup that would grow the run past the cap is undone and none after it runs. HarfBuzz leaves its buffer half
// written then and positions nothing (successful false); ours keeps the run as it was before that lookup, kerned.
void Substitution::apply(GlyphBuffer& buffer, const GlyphDefinitions& definitions) const {
    // No run's digest for a face without lookups (Georgia's 1.3 ns a character).
    if (planned.empty()) {
        return;
    }
    const std::size_t cap = std::max(buffer.glyphs().size() * growthFactor, leastGrowthCap);
    // HarfBuzz's serial starts again with each run (hb_buffer_t::enter).
    LigatureIds ids;
    GlyphDigest run = digestOf(buffer.glyphs());
    for (std::uint16_t slot : planned) {
        const SubstitutionLookup& lookup = lookups[slot];
        // Matched from piece 4c on; read now so the lookups their records name are.
        if (lookup.kind() == SubstitutionKind::Contextual || !lookup.mayApplyIn(run)) {
            continue;
        }
        if (lookup.kind() == SubstitutionKind::Ligature) {
            ligaturePass(lookup, buffer, definitions, ids);
        } else if (!pass(lookup, buffer, definitions, cap)) {
            return;
        }
        buffer.finishPass();
        // Made again from the glyphs the pass wrote, where HarfBuzz adds each glyph made to the old one: as cheap as
        // the pass, and glyphs replaced no longer let lookups through.
        run = digestOf(buffer.glyphs());
    }
}

} // namespace text
