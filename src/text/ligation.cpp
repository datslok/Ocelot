#include "text/ligation.h"

#include <algorithm>
#include <array>
#include <span>

namespace text {

namespace {

// HarfBuzz matches at most HB_MAX_CONTEXT_LENGTH glyphs (Ligature::apply): a longer ligature never applies.
constexpr std::size_t maxComponents = 64;
constexpr char32_t zeroWidthNonJoiner = 0x200C;

using Positions = std::array<std::size_t, maxComponents>;

enum class Step {
    Skip,
    Match,
    Fail,
};

// What the matcher makes of a glyph while looking for a component (matcher_t::may_skip, then may_match, as GSUB sets
// them: ZWJ passed over, ZWNJ and hidden ones not, auto_zwj on and auto_zwnj off outside contextual lookups): a glyph
// the lookup's flag skips is passed over; one that is the component matches; a default-ignorable is passed over but
// for ZWNJ and the hidden ones; anything else fails the ligature.
Step stepAt(const ShapingGlyph& glyph, std::uint16_t component, const SubstitutionLookup& lookup,
            const GlyphDefinitions& definitions) {
    if (definitions.skips(glyph.glyph, glyph.properties, lookup.flag(), lookup.markFilteringSet())) {
        return Step::Skip;
    }
    if (glyph.glyph == component) {
        return Step::Match;
    }
    const bool passedOver = glyph.defaultIgnorable && glyph.codePoint != zeroWidthNonJoiner && !glyph.hidden;
    return passedOver ? Step::Skip : Step::Fail;
}

// Where each of the ligature's components after the first stands, the first at index (match_input); false when one is
// not found before the run ends.
bool matchComponents(std::span<const ShapingGlyph> glyphs, std::size_t index, const Ligature& ligature,
                     const SubstitutionLookup& lookup, const GlyphDefinitions& definitions, Positions& positions) {
    positions[0] = index;
    std::size_t at = index;
    for (std::uint16_t component = 1; component < ligature.componentCount(); ++component) {
        Step step = Step::Skip;
        while (step == Step::Skip) {
            if (++at >= glyphs.size()) {
                return false;
            }
            step = stepAt(glyphs[at], ligature.component(component), lookup, definitions);
        }
        if (step == Step::Fail) {
            return false;
        }
        positions[component] = at;
    }
    return true;
}

// HarfBuzz's merge_clusters (hb-buffer.cc) over [start, end), start being the pass's place: each glyph there takes
// the smallest cluster; when that is not the last glyph's, the glyphs after it of the last glyph's cluster join too.
// HarfBuzz also merges glyphs already written when the smallest is not the first glyph's, which clusters growing left
// to right never let happen.
void mergeClusters(std::span<ShapingGlyph> glyphs, std::size_t start, std::size_t end) {
    std::uint32_t cluster = glyphs[start].cluster;
    for (std::size_t index = start + 1; index < end; ++index) {
        cluster = std::min(cluster, glyphs[index].cluster);
    }
    if (cluster != glyphs[end - 1].cluster) {
        while (end < glyphs.size() && glyphs[end - 1].cluster == glyphs[end].cluster) {
            ++end;
        }
    }
    for (std::size_t index = start; index < end; ++index) {
        glyphs[index].cluster = cluster;
    }
}

// The ligature made at its matched positions (ligate_input): clusters merged, its glyph in the first component's
// place, the glyphs passed over between components kept after it in order, the components gone. Ligated, it is no
// fallback space to size (_hb_ot_shape_fallback_spaces asks it was not). The place after its last component.
std::size_t ligate(std::vector<ShapingGlyph>& glyphs, const Positions& positions, const Ligature& ligature,
                   std::vector<ShapingGlyph>& written, const GlyphDefinitions& definitions) {
    const std::size_t count = ligature.componentCount();
    const std::size_t end = positions[count - 1] + 1;
    mergeClusters(glyphs, positions[0], end);
    ShapingGlyph made = substituted(glyphs[positions[0]], ligature.glyph(), definitions);
    made.fallbackSpace = false;
    written.push_back(made);
    for (std::size_t component = 1; component < count; ++component) {
        for (std::size_t between = positions[component - 1] + 1; between < positions[component]; ++between) {
            written.push_back(glyphs[between]);
        }
    }
    return end;
}

} // namespace

// A ligature of one component replaces its glyph in place, "not ... a ligated substitution"; one of none matches
// nothing, as HarfBuzz reads it.
std::optional<std::size_t> makeLigature(const SubstitutionLookup& lookup, std::vector<ShapingGlyph>& glyphs,
                                        std::size_t index, std::vector<ShapingGlyph>& written,
                                        const GlyphDefinitions& definitions) {
    Positions positions{};
    for (const LigatureSubtable& subtable : lookup.ligatureSubtables()) {
        const std::optional<LigatureSet> set = subtable.setFor(glyphs[index].glyph);
        if (!set) {
            continue;
        }
        for (std::uint16_t entry = 0; entry < set->size(); ++entry) {
            const Ligature ligature = set->ligature(entry);
            if (ligature.componentCount() == 1) {
                written.push_back(substituted(glyphs[index], ligature.glyph(), definitions));
                return index + 1;
            }
            if (ligature.componentCount() == 0 || ligature.componentCount() > maxComponents) {
                continue;
            }
            if (matchComponents(glyphs, index, ligature, lookup, definitions, positions)) {
                return ligate(glyphs, positions, ligature, written, definitions);
            }
        }
    }
    return std::nullopt;
}

} // namespace text
