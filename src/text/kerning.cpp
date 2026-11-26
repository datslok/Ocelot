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

// HarfBuzz's forward pass of a pair lookup (apply_forward, PairPosFormat1 and 2's apply) and of a kern subtable
// (hb_kern_machine_t): a glyph skipped starts no pair; else its pair is the next glyph neither skipped nor
// default-ignorable. A pair that does not match moves on one glyph; one that matches moves on to its second glyph, or
// past it when the pair positions the second glyph too. A kern subtable moves on to the second glyph either way, the
// same, as the glyphs between are skipped.
void forwardPass(std::span<const GlyphToKern> glyphs, std::span<ValueRecord> adjustments, auto skips,
                 auto adjustmentOf) {
    std::size_t first = 0;
    while (first < glyphs.size()) {
        if (skips(glyphs[first].glyph)) {
            ++first;
            continue;
        }
        std::size_t second = first + 1;
        while (second < glyphs.size() && (skips(glyphs[second].glyph) || glyphs[second].defaultIgnorable)) {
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

Kerning::Kerning(std::vector<PairLookup> lookups, std::vector<KernSubtable> kernSubtables, GlyphDefinitions definitions)
    : lookups(std::move(lookups)), kernSubtables(std::move(kernSubtables)), definitions(std::move(definitions)) {}

Kerning Kerning::read(const Font& font, std::uint32_t scriptTag) {
    auto definitions = readGlyphDefinitions(font);
    GlyphDefinitions glyphDefinitions = definitions ? std::move(*definitions) : GlyphDefinitions();
    const auto gpos = readGpos(font);
    const auto script = gpos ? chosenScript(*gpos, scriptTag) : std::nullopt;
    if (script && gpos->hasFeature(*script, tagOf("kern"))) {
        return Kerning(kernLookups(*gpos, *script), {}, std::move(glyphDefinitions));
    }
    auto kern = readKernTable(font);
    return Kerning({}, kern ? std::move(*kern) : std::vector<KernSubtable>(), std::move(glyphDefinitions));
}

// GPOS's lookups in LookupList order, or the kern table's subtables in the file's order, each over the whole run
// before the next (GPOS #lookup-table), so their values add.
void Kerning::apply(std::span<const GlyphToKern> glyphs, std::span<ValueRecord> adjustments) const {
    if (glyphs.size() != adjustments.size()) {
        throw std::invalid_argument("kerning's glyphs and adjustments of two lengths");
    }
    for (const PairLookup& lookup : lookups) {
        const auto skips = [&](std::uint16_t glyph) {
            return definitions.skips(glyph, lookup.flag(), lookup.markFilteringSet());
        };
        forwardPass(glyphs, adjustments, skips,
                    [&](std::uint16_t left, std::uint16_t right) { return lookup.adjustment(left, right); });
    }
    // HarfBuzz runs the kern table as a lookup of flag IgnoreMarks (hb_kern_machine_t::kern).
    const auto skipsMarks = [&](std::uint16_t glyph) { return definitions.skips(glyph, lookupFlag::ignoreMarks, 0); };
    for (const KernSubtable& subtable : kernSubtables) {
        forwardPass(glyphs, adjustments, skipsMarks,
                    [&](std::uint16_t left, std::uint16_t right) { return subtable.adjustment(left, right); });
    }
}

} // namespace text
