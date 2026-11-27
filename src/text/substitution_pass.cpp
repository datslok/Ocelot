#include "text/substitution_pass.h"

#include "text/context_apply.h"

#include <cstdint>
#include <optional>

namespace text {

namespace {

// Each pass costs the run's length over this (apply_string): lookups and stages repeat over a run an earlier lookup
// may have grown, and passing over a glyph is cheap.
constexpr std::size_t glyphsPerPassOperation = 16;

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

// A single or multiple substitution at the current glyph (SingleSubst, MultipleSubst): the first subtable covering it
// puts its Replacement in its place. An empty Sequence deletes the glyph, as Uniscribe and HarfBuzz allow though the
// spec does not.
bool replaceAt(const SubstitutionLookup& lookup, GlyphBuffer& buffer, ApplyContext& context) {
    const ShapingGlyph glyph = buffer.current();
    const std::optional<Replacement> replacement = lookup.replacementFor(glyph.glyph);
    if (!replacement) {
        return false;
    }
    const std::size_t count = replacement->size();
    if (buffer.writtenCount() + count > context.cap) {
        context.stopped = true;
        return false;
    }
    if (count == 0) {
        buffer.deleteCurrent();
        return true;
    }
    buffer.skipTo(buffer.at() + 1);
    if (count == 1) {
        buffer.write(substituted(glyph, replacement->glyph(0), context.definitions));
        return true;
    }
    writeSequence(glyph, *replacement, buffer, context.definitions);
    return true;
}

} // namespace

bool applyAt(const SubstitutionLookup& lookup, GlyphBuffer& buffer, ApplyContext& context) {
    switch (lookup.kind()) {
    case SubstitutionKind::Replacing:
        return replaceAt(lookup, buffer, context);
    case SubstitutionKind::Ligature:
        return makeLigature(lookup, buffer, context.definitions, context.ids);
    case SubstitutionKind::Contextual:
        return applyContextual(lookup, buffer, context);
    }
    return false;
}

// Writing a glyph as it is counts against the cap too: the output already at the cap with input left would pass it.
// The pass is charged before it starts, even if it applies at no glyph; out of budget, it does not run.
void pass(const SubstitutionLookup& lookup, GlyphBuffer& buffer, ApplyContext& context) {
    if (!buffer.charge(static_cast<std::int64_t>(buffer.glyphs().size() / glyphsPerPassOperation))) {
        context.stopped = true;
        return;
    }
    buffer.startPass();
    while (!buffer.atEnd() && !context.stopped) {
        const ShapingGlyph& glyph = buffer.current();
        const bool mayStart =
            lookup.mayStartAt(glyph.glyph) &&
            !context.definitions.skips(glyph.glyph, glyph.properties, lookup.flag(), lookup.markFilteringSet());
        if (mayStart && applyAt(lookup, buffer, context)) {
            continue;
        }
        if (context.stopped) {
            return;
        }
        if (buffer.writtenCount() + 1 > context.cap) {
            context.stopped = true;
            return;
        }
        buffer.copyCurrent();
    }
}

} // namespace text
