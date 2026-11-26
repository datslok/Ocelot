#include "text/kerning.h"

#include "text/layout_table.h"

#include <optional>
#include <stdexcept>
#include <utility>

namespace text {

namespace {

// GPOS's lookup type 2, Pair Adjustment Positioning.
constexpr std::uint16_t pairAdjustment = 2;

// The script GPOS lists, else the first of DFLT, dflt and latn it lists (hb_ot_layout_table_select_script: dflt for
// fonts that misspell DFLT, latn for old fonts that put every script's features there); nothing when none is.
std::optional<std::uint32_t> chosenScript(const LayoutTable& gpos, std::uint32_t scriptTag) {
    for (std::uint32_t tag : {scriptTag, tagOf("DFLT"), tagOf("dflt"), tagOf("latn")}) {
        if (gpos.hasScript(tag)) {
            return tag;
        }
    }
    return std::nullopt;
}

std::vector<PairLookup> kernLookups(const LayoutTable& gpos, std::uint32_t script) {
    std::vector<PairLookup> lookups;
    for (std::uint16_t index : gpos.lookupIndices(script, tagOf("kern"))) {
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

// Whether a pass checks a pair's first glyph against its lookup flag: a pair lookup does (apply_forward checks the
// current glyph), the kern table's machine does not (hb_kern_machine_t checks only the glyphs after it).
enum class FirstGlyph {
    Checked,
    Unchecked,
};

// HarfBuzz's forward pass of a pair lookup (apply_forward, PairPosFormat1 and 2's apply) and of a kern subtable
// (hb_kern_machine_t): a glyph skipped starts no pair, when the first glyph is checked; else its pair is the next
// glyph neither skipped nor default-ignorable. A pair that does not match moves on one glyph; one that matches moves
// on to its second glyph, or past it when the pair positions the second glyph too. A kern subtable moves on to the
// second glyph either way, the same, as the glyphs between are skipped.
void forwardPass(std::span<const GlyphToKern> glyphs, std::span<ValueRecord> adjustments, FirstGlyph firstGlyph,
                 auto skips, auto adjustmentOf) {
    std::size_t first = 0;
    while (first < glyphs.size()) {
        if (firstGlyph == FirstGlyph::Checked && skips(glyphs[first])) {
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
Kerning Kerning::read(const Font& font, std::uint32_t scriptTag) {
    auto definitions = readGlyphDefinitions(font);
    GlyphDefinitions glyphDefinitions = definitions ? std::move(*definitions) : GlyphDefinitions();
    const auto gpos = readGpos(font);
    const auto script = gpos ? chosenScript(*gpos, scriptTag) : std::nullopt;
    if (script && gpos->hasFeature(*script, tagOf("kern"))) {
        return Kerning(kernLookups(*gpos, *script), {}, std::move(glyphDefinitions), true, false);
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
void Kerning::apply(std::span<const GlyphToKern> glyphs, std::span<ValueRecord> adjustments) const {
    if (glyphs.size() != adjustments.size()) {
        throw std::invalid_argument("kerning's glyphs and adjustments of two lengths");
    }
    for (const PairLookup& lookup : lookups) {
        const auto skips = [&](const GlyphToKern& glyph) {
            return definitions.skips(glyph.glyph, glyph.properties, lookup.flag(), lookup.markFilteringSet());
        };
        forwardPass(glyphs, adjustments, FirstGlyph::Checked, skips,
                    [&](std::uint16_t left, std::uint16_t right) { return lookup.adjustment(left, right); });
    }
    // HarfBuzz runs the kern table as a lookup of flag IgnoreMarks (hb_kern_machine_t::kern).
    const auto skipsMarks = [&](const GlyphToKern& glyph) {
        return definitions.skips(glyph.glyph, glyph.properties, lookupFlag::ignoreMarks, 0);
    };
    for (const KernSubtable& subtable : kernSubtables) {
        forwardPass(glyphs, adjustments, FirstGlyph::Unchecked, skipsMarks,
                    [&](std::uint16_t left, std::uint16_t right) { return subtable.adjustment(left, right); });
    }
}

} // namespace text
