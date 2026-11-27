#include "context_fonts.h"

#include "font_builder.h"
#include "shaper_comparison.h"

#include "text/shaper.h"

namespace test {

namespace {

std::vector<std::vector<std::uint8_t>> coverages(const std::vector<Position>& positions) {
    std::vector<std::vector<std::uint8_t>> result;
    for (const Position& position : positions) {
        result.push_back(coverageFormat1(position));
    }
    return result;
}

} // namespace

std::vector<std::uint8_t> contextSubtable(const ContextFields& fields) {
    return contextFormat3({.chained = true,
                           .backtrack = coverages(fields.backtrack),
                           .input = coverages(fields.input),
                           .lookahead = coverages(fields.lookahead),
                           .records = fields.records});
}

LayoutLookup contextLookup(const ContextFields& fields, std::uint16_t flag) {
    return {.type = gsubType::chainedContext, .flag = flag, .subtables = {contextSubtable(fields)}};
}

LayoutLookup singleLookup(const Glyphs& covered, std::int16_t delta) {
    return {.type = gsubType::single, .subtables = {singleSubstFormat1(coverageFormat1(covered), delta)}};
}

LayoutLookup substitutesLookup(const Glyphs& covered, const Glyphs& substitutes) {
    return {.type = gsubType::single, .subtables = {singleSubstFormat2(coverageFormat1(covered), substitutes)}};
}

LayoutLookup multipleLookup(std::uint16_t covered, const Glyphs& sequence) {
    return {.type = gsubType::multiple, .subtables = {multipleSubstFormat1(coverageFormat1({covered}), {sequence})}};
}

LayoutLookup ligatureLookup(const Glyphs& components, std::uint16_t made, std::uint16_t flag) {
    const Glyphs later(components.begin() + 1, components.end());
    return {.type = gsubType::ligature,
            .flag = flag,
            .subtables = {ligatureSubstFormat1(coverageFormat1({components.front()}),
                                               {{{.glyph = made, .laterComponents = later}}})}};
}

std::vector<LayoutLookup> chainOf(std::uint16_t depth) {
    std::vector<LayoutLookup> lookups;
    for (std::uint16_t index = 0; index < depth; ++index) {
        lookups.push_back(
            contextLookup({.input = {{letterA}}, .records = {{0, static_cast<std::uint16_t>(index + 1)}}}));
    }
    lookups.push_back(singleLookup({letterA}, 1));
    return lookups;
}

OpenedFont contextFont(const std::vector<LayoutLookup>& lookups, const std::vector<std::uint16_t>& planned,
                       const std::string& feature) {
    return gsubFont({.characters = {U'A', U'B', U'C', U'D', acuteAccent},
                     .extraGlyphs = 3,
                     .lookups = lookups,
                     .feature = feature,
                     .featureLookups = planned});
}

Glyphs glyphsShaped(const OpenedFont& font, std::u16string_view run) {
    text::Shaper shaper = font.latinShaper();
    return glyphsOf(shaped(shaper, run));
}

std::string harfBuzzDifference(const OpenedFont& font, std::u16string_view run) {
    text::Shaper shaper = font.latinShaper();
    return differenceWithoutOffsets(shaper, font, run);
}

} // namespace test
