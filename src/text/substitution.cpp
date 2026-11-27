#include "text/substitution.h"

#include "text/layout_table.h"
#include "text/substitution_pass.h"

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

// HarfBuzz's cap on a run's growth (hb_buffer_t::enter, hb-limits.hh): HB_BUFFER_MAX_LEN_FACTOR glyphs a glyph the
// run started with, at least HB_BUFFER_MAX_LEN_MIN; HarfBuzz refuses to grow past it (hb_buffer_t::enlarge).
constexpr std::size_t growthFactor = 512;
constexpr std::size_t leastGrowthCap = 65536;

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
// written then and positions nothing (successful false); ours keeps the run as it was before that lookup, kerned. A
// pass that writes no glyph it has read is undone by not finishing it; one that may (mayChangeLength) by a copy.
void Substitution::apply(GlyphBuffer& buffer, const GlyphDefinitions& definitions) const {
    // No run's digest for a face without lookups (Georgia's 1.3 ns a character).
    if (planned.empty()) {
        return;
    }
    // HarfBuzz's serial starts again with each run (hb_buffer_t::enter).
    LigatureIds ids;
    ApplyContext context = {
        .definitions = definitions,
        .ids = ids,
        .cap = std::max(buffer.glyphs().size() * growthFactor, leastGrowthCap),
    };
    GlyphDigest run = digestOf(buffer.glyphs());
    for (std::uint16_t slot : planned) {
        const SubstitutionLookup& lookup = lookups[slot];
        // Matched from piece 4c, applied from 4d2; read now so the lookups their records name are.
        if (lookup.kind() == SubstitutionKind::Contextual || !lookup.mayApplyIn(run)) {
            continue;
        }
        if (lookup.mayChangeLength()) {
            buffer.saveGlyphs();
        }
        pass(lookup, buffer, context);
        if (context.stopped) {
            if (lookup.mayChangeLength()) {
                buffer.restoreGlyphs();
            }
            return;
        }
        buffer.finishPass();
        // Made again from the glyphs the pass wrote, where HarfBuzz adds each glyph made to the old one: as cheap as
        // the pass, and glyphs replaced no longer let lookups through.
        run = digestOf(buffer.glyphs());
    }
}

} // namespace text
