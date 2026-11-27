#include "text/kerning.h"

#include "text/layout_table.h"
#include "text/lookup_plan.h"

#include <array>
#include <optional>
#include <stdexcept>
#include <utility>

namespace text {

namespace {

// GPOS's lookup type 2, Pair Adjustment Positioning.
constexpr std::uint16_t pairAdjustment = 2;

// The kern feature alone, until GPOS's other features come with mark placement (ROADMAP.md, Latin shaping).
constexpr std::array<PlannedFeature, 1> kernFeature = {{{.tag = tagOf("kern")}}};

std::vector<PairLookup> kernLookups(const LayoutTable& gpos, const LookupPlan& plan) {
    std::vector<PairLookup> lookups;
    for (std::uint16_t index : plan.stages.front()) {
        const auto lookup = gpos.lookup(index);
        if (!lookup || lookup->type != pairAdjustment) {
            continue;
        }
        if (auto pairs = PairLookup::read(*lookup)) {
            lookups.push_back(std::move(*pairs));
        }
    }
    return lookups;
}

// HarfBuzz's forward pass of a pair lookup (apply_forward, PairPosFormat1 and 2's apply) and of a kern subtable
// (hb_kern_machine_t): a glyph that may not start a pair is passed over; else its pair is the next glyph neither
// skipped nor default-ignorable. A pair that does not match moves on one glyph; one that matches moves
// on to its second glyph, or past it when the pair positions the second glyph too. A kern subtable moves on to the
// second glyph either way, the same, as the glyphs between are skipped.
void forwardPass(std::span<const ShapingGlyph> glyphs, std::span<ValueRecord> adjustments, auto mayStart, auto skips,
                 auto adjustmentOf) {
    std::size_t first = 0;
    while (first < glyphs.size()) {
        if (!mayStart(glyphs[first])) {
            ++first;
            continue;
        }
        std::size_t second = first + 1;
        while (second < glyphs.size() && (skips(glyphs[second]) || glyphs[second].defaultIgnorable)) {
            ++second;
        }
        if (second == glyphs.size()) {
            return;
        }
        const std::optional<PairAdjustment> adjustment = adjustmentOf(glyphs[first].glyph, glyphs[second].glyph);
        if (!adjustment) {
            ++first;
            continue;
        }
        adjustments[first] += adjustment->first;
        adjustments[second] += adjustment->second;
        first = adjustment->positionsSecond ? second + 1 : second;
    }
}

} // namespace

Kerning::Kerning(std::vector<PairLookup> lookups, std::vector<KernSubtable> kernSubtables, GlyphDefinitions definitions,
                 bool marksZeroed, bool zeroedMarksShifted)
    : lookups(std::move(lookups)), kernSubtables(std::move(kernSubtables)), definitions(std::move(definitions)),
      marksZeroed(marksZeroed), zeroedMarksShifted(zeroedMarksShifted) {}

// Marks as hb_ot_shape_planner_t::compile decides for the default shaper: zeroed unless the kern table kerns and has
// a state machine; shifted back only when GPOS is missing or broken (HarfBuzz reads a broken one as none), and not
// when the kern table kerns with a cross-stream subtable.
Kerning Kerning::read(const Font& font, std::uint32_t scriptTag, std::uint32_t languageTag) {
    auto definitions = readGlyphDefinitions(font);
    GlyphDefinitions glyphDefinitions = definitions ? std::move(*definitions) : GlyphDefinitions();
    const auto gpos = readGpos(font);
    const LookupPlan plan =
        gpos ? planLookups(*gpos, LayoutKind::Gpos, scriptTag, languageTag, kernFeature) : LookupPlan();
    if (plan.hasFeature(tagOf("kern"))) {
        return Kerning(kernLookups(*gpos, plan), {}, std::move(glyphDefinitions), true, false);
    }
    auto kern = readKernTable(font);
    if (!kern) {
        return Kerning({}, {}, std::move(glyphDefinitions), true, !gpos.has_value());
    }
    return Kerning({}, std::move(kern->subtables), std::move(glyphDefinitions), !kern->hasStateMachine,
                   !gpos.has_value() && !kern->hasCrossStream);
}

// GPOS's lookups in LookupList order, or the kern table's subtables in the file's order, each over the whole run
// before the next (GPOS #lookup-table), so their values add.
void Kerning::apply(std::span<const ShapingGlyph> glyphs, std::span<ValueRecord> adjustments) const {
    if (glyphs.size() != adjustments.size()) {
        throw std::invalid_argument("kerning's glyphs and adjustments of two lengths");
    }
    // Kerning changes no glyph, so the run's digest is made once.
    const GlyphDigest run = lookups.empty() ? GlyphDigest() : digestOf(glyphs);
    for (const PairLookup& lookup : lookups) {
        if (!lookup.mayApplyIn(run)) {
            continue;
        }
        const auto skips = [&](const ShapingGlyph& glyph) {
            return definitions.skips(glyph.glyph, glyph.properties, lookup.flag(), lookup.markFilteringSet());
        };
        // The digest first, as HarfBuzz's apply_forward, so a glyph no subtable covers costs no look at GDEF.
        const auto mayStart = [&](const ShapingGlyph& glyph) {
            return lookup.mayStartAt(glyph.glyph) && !skips(glyph);
        };
        forwardPass(glyphs, adjustments, mayStart, skips,
                    [&](std::uint16_t left, std::uint16_t right) { return lookup.adjustment(left, right); });
    }
    // HarfBuzz runs the kern table as a lookup of flag IgnoreMarks (hb_kern_machine_t::kern), but its machine checks
    // only the glyphs after the first, so any glyph may start a pair.
    const auto skipsMarks = [&](const ShapingGlyph& glyph) {
        return definitions.skips(glyph.glyph, glyph.properties, lookupFlag::ignoreMarks, 0);
    };
    const auto anyGlyph = [](const ShapingGlyph&) { return true; };
    for (const KernSubtable& subtable : kernSubtables) {
        forwardPass(glyphs, adjustments, anyGlyph, skipsMarks,
                    [&](std::uint16_t left, std::uint16_t right) { return subtable.adjustment(left, right); });
    }
}

} // namespace text
