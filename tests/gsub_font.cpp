#include "gsub_font.h"

#include "harfbuzz_shaper.h"
#include "shaper_comparison.h"
#include "test.h"

#include "text/layout_table.h"

#include <algorithm>

namespace test {

OpenedFont gsubFont(const GsubFontFields& fields) {
    const std::size_t glyphCount = 1 + fields.characters.size() + fields.extraGlyphs;
    auto tables = fontWithGlyphs(std::vector<std::vector<std::uint8_t>>(glyphCount));
    std::vector<Format12Group> groups;
    for (std::size_t index = 0; index < fields.characters.size(); ++index) {
        const char32_t character = fields.characters[index];
        groups.push_back({.startCharCode = character,
                          .endCharCode = character,
                          .startGlyphID = static_cast<std::uint32_t>(index + 1)});
    }
    std::ranges::sort(groups, {}, &Format12Group::startCharCode);
    tables = withTable(tables, cmapTable({{.platformID = 3, .encodingID = 10, .subtable = format12Subtable(groups)}}));
    std::vector<std::uint16_t> lookupIndices;
    for (std::uint16_t index = 0; index < fields.lookups.size(); ++index) {
        lookupIndices.push_back(index);
    }
    tables = withTable(tables,
                       layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}},
                                   {{.tag = fields.feature, .lookups = fields.featureLookups.value_or(lookupIndices)}},
                                   fields.lookups, "GSUB"));
    for (const auto& table : {fields.gdef, fields.kern}) {
        if (table) {
            tables = withTable(tables, *table);
        }
    }
    return OpenedFont(fontFile(tables));
}

text::SubstitutionLookup lookupOf(const OpenedFont& font, std::uint16_t index) {
    const auto gsub = text::readGsub(font.font);
    REQUIRE(gsub.has_value());
    const auto lookup = gsub->lookup(index);
    REQUIRE(lookup.has_value());
    return text::SubstitutionLookup::read(*lookup, font.font.maxp.numGlyphs).value();
}

text::GlyphDigest digestOf(std::initializer_list<std::uint16_t> glyphs) {
    text::GlyphDigest digest;
    for (std::uint16_t glyph : glyphs) {
        digest.add(glyph);
    }
    return digest;
}

std::string differenceWithoutOffsets(text::Shaper& shaper, const OpenedFont& font, std::u16string_view run) {
    return differenceFromHarfBuzz(shaper, font.bytes, 0, run, Offsets::Skipped);
}

std::vector<std::uint16_t> glyphsOf(const std::vector<text::ShapedGlyph>& glyphs) {
    std::vector<std::uint16_t> numbers;
    for (const text::ShapedGlyph& glyph : glyphs) {
        numbers.push_back(glyph.glyph);
    }
    return numbers;
}

std::vector<std::uint32_t> clustersOf(const std::vector<text::ShapedGlyph>& glyphs) {
    std::vector<std::uint32_t> clusters;
    for (const text::ShapedGlyph& glyph : glyphs) {
        clusters.push_back(glyph.cluster);
    }
    return clusters;
}

} // namespace test
