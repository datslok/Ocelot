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

std::vector<PairLookup> kernLookups(const Font& font, std::uint32_t scriptTag) {
    std::vector<PairLookup> lookups;
    const auto gpos = readGpos(font);
    const auto script = gpos ? chosenScript(*gpos, scriptTag) : std::nullopt;
    if (!script) {
        return lookups;
    }
    for (std::uint16_t index : gpos->lookupIndices(*script, tagOf("kern"))) {
        const auto lookup = gpos->lookup(index);
        if (!lookup || lookup->type != pairAdjustment) {
            continue;
        }
        if (auto pairs = PairLookup::read(*lookup)) {
            lookups.push_back(std::move(*pairs));
        }
    }
    return lookups;
}

} // namespace

Kerning::Kerning(std::vector<PairLookup> lookups, GlyphDefinitions definitions)
    : lookups(std::move(lookups)), definitions(std::move(definitions)) {}

Kerning Kerning::read(const Font& font, std::uint32_t scriptTag) {
    auto definitions = readGlyphDefinitions(font);
    return Kerning(kernLookups(font, scriptTag), definitions ? std::move(*definitions) : GlyphDefinitions());
}

// The lookups in LookupList order, each over the whole run before the next (GPOS #lookup-table), so their values add.
void Kerning::apply(std::span<const std::uint16_t> glyphs, std::span<ValueRecord> adjustments) const {
    if (glyphs.size() != adjustments.size()) {
        throw std::invalid_argument("kerning's glyphs and adjustments of two lengths");
    }
    for (const PairLookup& lookup : lookups) {
        applyLookup(lookup, glyphs, adjustments);
    }
}

// HarfBuzz's forward pass of a pair lookup (apply_forward, PairPosFormat1 and 2's apply): a glyph the lookup skips
// starts no pair; else its pair is the next glyph it does not skip. A pair no subtable matches moves on one glyph; one
// that matches moves on to its second glyph, or past it when the pair positions the second glyph too.
void Kerning::applyLookup(const PairLookup& lookup, std::span<const std::uint16_t> glyphs,
                          std::span<ValueRecord> adjustments) const {
    const auto skips = [&](std::size_t index) {
        return definitions.skips(glyphs[index], lookup.flag(), lookup.markFilteringSet());
    };
    std::size_t first = 0;
    while (first < glyphs.size()) {
        if (skips(first)) {
            ++first;
            continue;
        }
        std::size_t second = first + 1;
        while (second < glyphs.size() && skips(second)) {
            ++second;
        }
        if (second == glyphs.size()) {
            return;
        }
        const auto adjustment = lookup.adjustment(glyphs[first], glyphs[second]);
        if (!adjustment) {
            ++first;
            continue;
        }
        adjustments[first] += adjustment->first;
        adjustments[second] += adjustment->second;
        first = adjustment->positionsSecond ? second + 1 : second;
    }
}

} // namespace text
