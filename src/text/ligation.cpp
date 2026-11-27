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

// Whether a later component may come from where it stands (match_input: "Ligatures cannot be formed across glyphs
// attached to different components of previous ligatures"). When the first component is inside an earlier ligature,
// each later one must be inside the same component of it, unless that ligature, the last glyph written of its id that
// is the ligature itself, is one the lookup skips (harfbuzz issue 545); else a later one inside a ligature must be
// inside the first component's own.
class ComponentCheck {
public:
    explicit ComponentCheck(const ShapingGlyph& first)
        : firstId(ligatureId(first)), firstComponent(ligatureComponent(first)) {}

    bool allows(const ShapingGlyph& glyph, std::span<const ShapingGlyph> written, const SubstitutionLookup& lookup,
                const GlyphDefinitions& definitions) {
        const std::uint8_t id = ligatureId(glyph);
        const std::uint8_t component = ligatureComponent(glyph);
        if (firstId == 0 || firstComponent == 0) {
            return id == 0 || component == 0 || id == firstId;
        }
        if (id == firstId && component == firstComponent) {
            return true;
        }
        if (base == Base::NotChecked) {
            base = ligatureSkipped(written, lookup, definitions) ? Base::MaySkip : Base::MayNotSkip;
        }
        return base == Base::MaySkip;
    }

private:
    enum class Base {
        NotChecked,
        MayNotSkip,
        MaySkip,
    };

    bool ligatureSkipped(std::span<const ShapingGlyph> written, const SubstitutionLookup& lookup,
                         const GlyphDefinitions& definitions) const {
        for (auto glyph = written.rbegin(); glyph != written.rend() && ligatureId(*glyph) == firstId; ++glyph) {
            if (ligatureComponent(*glyph) == 0) {
                return definitions.skips(glyph->glyph, glyph->properties, lookup.flag(), lookup.markFilteringSet());
            }
        }
        return false;
    }

    std::uint8_t firstId = 0;
    std::uint8_t firstComponent = 0;
    Base base = Base::NotChecked;
};

// Where each of the ligature's components after the first stands, the first at index (match_input), and how many
// components they stand for together; false when one is not found before the run ends, or may not be taken.
bool matchComponents(std::span<const ShapingGlyph> glyphs, std::size_t index, const Ligature& ligature,
                     const SubstitutionLookup& lookup, const GlyphDefinitions& definitions,
                     std::span<const ShapingGlyph> written, Positions& positions, unsigned& totalComponents) {
    ComponentCheck check(glyphs[index]);
    positions[0] = index;
    totalComponents = componentCount(glyphs[index]);
    std::size_t at = index;
    for (std::uint16_t component = 1; component < ligature.componentCount(); ++component) {
        Step step = Step::Skip;
        while (step == Step::Skip) {
            if (++at >= glyphs.size()) {
                return false;
            }
            step = stepAt(glyphs[at], ligature.component(component), lookup, definitions);
        }
        if (step == Step::Fail || !check.allows(glyphs[at], written, lookup, definitions)) {
            return false;
        }
        positions[component] = at;
        totalComponents += componentsInLigation(glyphs[at]);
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

// The component a mark that followed component `component` of a glyph standing for `glyphComponents` follows in the
// new ligature, components so far counted (ligate_input): its own when it had one, else the glyph's last.
unsigned renumbered(unsigned component, unsigned glyphComponents, unsigned componentsSoFar) {
    if (component == 0) {
        component = glyphComponents;
    }
    return componentsSoFar - glyphComponents + std::min(component, glyphComponents);
}

// What the ligature is (ligate_input, harfbuzz issue 1109): of a base glyph and marks, a base glyph still, which marks
// after may attach to; of marks, a mark keeping its own id and component, so it can sit on an earlier ligature; else a
// ligature, given a new id.
enum class Kind {
    OfBaseAndMarks,
    OfMarks,
    Ligature,
};

Kind kindOf(std::span<const ShapingGlyph> glyphs, const Positions& positions, std::size_t count) {
    for (std::size_t component = 1; component < count; ++component) {
        if (glyphs[positions[component]].properties.glyphClass != GlyphClass::Mark) {
            return Kind::Ligature;
        }
    }
    switch (glyphs[positions[0]].properties.glyphClass) {
    case GlyphClass::Base:
        return Kind::OfBaseAndMarks;
    case GlyphClass::Mark:
        return Kind::OfMarks;
    default:
        return Kind::Ligature;
    }
}

// The ligature made at its matched positions (ligate_input): clusters merged; its glyph in the first component's
// place, ligated, a ligature by class without GDEF's when it is one; the glyphs passed over between components kept
// after it in order, each mark numbered by the component it follows; the components gone; then the marks after it
// that followed its last component, when that was a ligature, numbered as its. The place after its last component.
// HarfBuzz also reads the first character's General_Category as Lo where it was Mn, for mark placement (piece 5).
std::size_t ligate(std::span<ShapingGlyph> glyphs, const Positions& positions, const Ligature& ligature,
                   unsigned totalComponents, GlyphBuffer& buffer, const GlyphDefinitions& definitions,
                   LigatureIds& ids) {
    const std::size_t count = ligature.componentCount();
    const std::size_t end = positions[count - 1] + 1;
    mergeClusters(glyphs, positions[0], end);
    const Kind kind = kindOf(glyphs, positions, count);
    const bool isLigature = kind == Kind::Ligature;
    const std::uint8_t id = isLigature ? ids.next() : 0;
    ShapingGlyph& first = glyphs[positions[0]];
    std::uint8_t lastId = ligatureId(first);
    unsigned lastComponents = componentCount(first);
    unsigned componentsSoFar = lastComponents;
    if (isLigature) {
        setLigature(first, id, totalComponents);
    }
    const GlyphClass guess = isLigature ? GlyphClass::Ligature : GlyphClass::Unlisted;
    buffer.write(substituted(first, ligature.glyph(), definitions, Made::Ligated, guess));
    for (std::size_t component = 1; component < count; ++component) {
        for (std::size_t between = positions[component - 1] + 1; between < positions[component]; ++between) {
            ShapingGlyph& passed = glyphs[between];
            if (isLigature) {
                const unsigned number = renumbered(ligatureComponent(passed), lastComponents, componentsSoFar);
                setLigatureComponent(passed, id, number);
            }
            buffer.write(passed);
        }
        const ShapingGlyph& taken = glyphs[positions[component]];
        lastId = ligatureId(taken);
        lastComponents = componentsInLigation(taken);
        componentsSoFar += lastComponents;
    }
    if (kind != Kind::OfMarks && lastId != 0) {
        for (std::size_t after = end; after < glyphs.size() && ligatureId(glyphs[after]) == lastId; ++after) {
            const unsigned component = ligatureComponent(glyphs[after]);
            if (component == 0) {
                break;
            }
            setLigatureComponent(glyphs[after], id, renumbered(component, lastComponents, componentsSoFar));
        }
    }
    return end;
}

} // namespace

// A ligature of one component replaces its glyph in place, "not ... a ligated substitution"; one of none matches
// nothing, as HarfBuzz reads it.
bool makeLigature(const SubstitutionLookup& lookup, GlyphBuffer& buffer, const GlyphDefinitions& definitions,
                  LigatureIds& ids) {
    const std::span<ShapingGlyph> glyphs = buffer.inputGlyphs();
    const std::size_t index = buffer.at();
    Positions positions{};
    unsigned totalComponents = 0;
    for (const LigatureSubtable& subtable : lookup.ligatureSubtables()) {
        const std::optional<LigatureSet> set = subtable.setFor(glyphs[index].glyph);
        if (!set) {
            continue;
        }
        for (std::uint16_t entry = 0; entry < set->size(); ++entry) {
            const Ligature ligature = set->ligature(entry);
            if (ligature.componentCount() == 1) {
                buffer.write(substituted(glyphs[index], ligature.glyph(), definitions));
                buffer.skipTo(index + 1);
                return true;
            }
            if (ligature.componentCount() == 0 || ligature.componentCount() > maxComponents) {
                continue;
            }
            if (matchComponents(glyphs, index, ligature, lookup, definitions, buffer.written(), positions,
                                totalComponents)) {
                buffer.skipTo(ligate(glyphs, positions, ligature, totalComponents, buffer, definitions, ids));
                return true;
            }
        }
    }
    return false;
}

} // namespace text
