#include "font_builder.h"
#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/font.h"
#include "text/glyph_definitions.h"
#include "text/glyph_properties_cache.h"
#include "text/layout_table.h"

#include <cstdint>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// GDEF: glyph classes, every DejaVu Sans glyph against fontTools' dump; mark attachment classes and mark glyph sets;
// each refusal; which glyphs each lookup flag skips, in the spec's order; the shaper's cache of glyph properties.

namespace {

// A font of the minimal tables and this GDEF (or none), kept with its bytes, which the definitions read from it view.
class GdefFont {
public:
    explicit GdefFont(std::optional<test::FontTable> gdef)
        : bytes(test::fontFile(gdef ? test::withTable(test::minimalFont(), *gdef) : test::minimalFont())) {}
    explicit GdefFont(std::vector<std::uint8_t> fontBytes) : bytes(std::move(fontBytes)) {}
    GdefFont(const GdefFont&) = delete;
    GdefFont& operator=(const GdefFont&) = delete;

    text::Font font() const {
        const auto opened = text::openFont(base::ByteView(bytes));
        if (!opened) {
            throw std::runtime_error(std::format("font refused: {}", text::nameOf(opened.error())));
        }
        return *opened;
    }

    std::expected<text::GlyphDefinitions, text::FontError> definitions() const {
        return text::readGlyphDefinitions(font());
    }

    // The definitions, which must read.
    text::GlyphDefinitions read() const {
        const auto read = definitions();
        REQUIRE(read.has_value());
        return *read;
    }

private:
    std::vector<std::uint8_t> bytes;
};

std::string_view refusalOf(const test::GdefFields& fields) {
    const auto definitions = GdefFont(test::gdefTable(fields)).definitions();
    return definitions ? "read" : text::nameOf(definitions.error());
}

std::string_view refusalOf(const test::FontTable& gdef) {
    const auto definitions = GdefFont(gdef).definitions();
    return definitions ? "read" : text::nameOf(definitions.error());
}

// Glyph classes 1 base, 2 ligature, 3, 4 and 6 marks, 5 component, 0 and 7 unlisted; marks 3 and 4 of attachment
// classes 1 and 2, mark 6 of none; mark glyph set 0 holds mark 3, set 1 marks 4 and 6.
test::GdefFields everyKindOfGlyph() {
    return {
        .glyphClassDef = test::classDefFormat1(1, {1, 2, 3, 3, 4, 3}),
        .markAttachClassDef = test::classDefFormat1(3, {1, 2}),
        .markGlyphSets = {{test::coverageFormat1({3}), test::coverageFormat1({4, 6})}},
        .minorVersion = 2,
    };
}

// The glyphs 0 to 7 a lookup of this flag and set skips, as a string of their numbers.
std::string skipped(const text::GlyphDefinitions& definitions, std::uint16_t flag, std::uint16_t set = 0) {
    std::string glyphs;
    for (std::uint16_t glyph = 0; glyph < 8; ++glyph) {
        if (definitions.skips(glyph, definitions.propertiesOf(glyph), flag, set)) {
            glyphs += std::to_string(glyph);
        }
    }
    return glyphs;
}

} // namespace

// Each part read from the offset its header names: glyph classes, mark attachment classes, mark glyph sets.
TEST(glyphDefinitionsParts) {
    const GdefFont font(test::gdefTable(everyKindOfGlyph()));
    const text::GlyphDefinitions definitions = font.read();
    CHECK_EQUAL(definitions.glyphClasses.classOf(0), 0);
    CHECK_EQUAL(definitions.glyphClasses.classOf(1), 1);
    CHECK_EQUAL(definitions.glyphClasses.classOf(3), 3);
    CHECK_EQUAL(definitions.glyphClasses.classOf(5), 4);
    CHECK_EQUAL(definitions.markAttachClasses.classOf(3), 1);
    CHECK_EQUAL(definitions.markAttachClasses.classOf(4), 2);
    CHECK_EQUAL(definitions.markAttachClasses.classOf(6), 0);
    REQUIRE_EQUAL(definitions.markGlyphSets.size(), 2u);
    CHECK(definitions.markGlyphSets[0].indexOf(3) == 0u);
    CHECK(definitions.markGlyphSets[1].indexOf(6) == 1u);
    CHECK(definitions.markGlyphSets[1].indexOf(3) == std::nullopt);
}

// A glyph's properties: its class, and its attachment class for a mark alone, as HarfBuzz's get_glyph_props, though
// the attachment classes list base glyph 1 and component 5 too.
TEST(glyphDefinitionsPropertiesOf) {
    auto fields = everyKindOfGlyph();
    fields.markAttachClassDef = test::classDefFormat1(1, {2, 0, 1, 2, 3});
    const GdefFont font(test::gdefTable(fields));
    const text::GlyphDefinitions definitions = font.read();
    CHECK(definitions.propertiesOf(1).glyphClass == text::GlyphClass::Base);
    CHECK_EQUAL(definitions.propertiesOf(1).markAttachClass, 0);
    CHECK(definitions.propertiesOf(3).glyphClass == text::GlyphClass::Mark);
    CHECK_EQUAL(definitions.propertiesOf(3).markAttachClass, 1);
    CHECK_EQUAL(definitions.propertiesOf(4).markAttachClass, 2);
    CHECK(definitions.propertiesOf(5).glyphClass == text::GlyphClass::Component);
    CHECK_EQUAL(definitions.propertiesOf(5).markAttachClass, 0);
    CHECK(definitions.propertiesOf(7).glyphClass == text::GlyphClass::Unlisted);
}

// Through the cache: glyphs 1 (base) and 257 (ligature) share a slot, each read right after the other; mark 3, of
// attachment class 2, keeps it however often asked, as marks are not kept, also after base glyph 259 of its slot.
TEST(glyphPropertiesCacheReadsAsGdef) {
    const GdefFont font(test::gdefTable({
        .glyphClassDef = test::classDefFormat2({
            {.startGlyph = 1, .endGlyph = 1, .value = 1},
            {.startGlyph = 3, .endGlyph = 3, .value = 3},
            {.startGlyph = 257, .endGlyph = 257, .value = 2},
            {.startGlyph = 259, .endGlyph = 259, .value = 1},
        }),
        .markAttachClassDef = test::classDefFormat1(3, {2}),
    }));
    const text::GlyphDefinitions definitions = font.read();
    text::GlyphPropertiesCache cache;
    const auto classOf = [&](std::uint16_t glyph) {
        return cache.propertiesOf(definitions, glyph, 0, false).glyphClass;
    };
    const auto attachmentOf = [&](std::uint16_t glyph) {
        return cache.propertiesOf(definitions, glyph, 0, false).markAttachClass;
    };
    for (int round = 0; round < 2; ++round) {
        CHECK(classOf(1) == text::GlyphClass::Base);
        CHECK(classOf(257) == text::GlyphClass::Ligature);
    }
    CHECK(classOf(2) == text::GlyphClass::Unlisted);
    CHECK(classOf(2) == text::GlyphClass::Unlisted);
    CHECK(classOf(3) == text::GlyphClass::Mark);
    CHECK_EQUAL(attachmentOf(3), 2);
    CHECK_EQUAL(attachmentOf(3), 2);
    CHECK(classOf(259) == text::GlyphClass::Base);
    CHECK_EQUAL(attachmentOf(3), 2);
    CHECK(classOf(259) == text::GlyphClass::Base);
}

// Without GDEF's classes, the character's, never cached by glyph: glyph 1 a base glyph for a, a mark for U+0301.
TEST(glyphPropertiesCacheWithoutGlyphClasses) {
    constexpr char32_t combiningAcute = 0x0301;
    const GdefFont font(std::nullopt);
    const text::GlyphDefinitions definitions = font.read();
    text::GlyphPropertiesCache cache;
    CHECK(cache.propertiesOf(definitions, 1, U'a', false).glyphClass == text::GlyphClass::Base);
    CHECK(cache.propertiesOf(definitions, 1, combiningAcute, false).glyphClass == text::GlyphClass::Mark);
    CHECK(cache.propertiesOf(definitions, 1, U'a', false).glyphClass == text::GlyphClass::Base);
}

// Mark glyph sets only from version 1.2, whose header has their offset; version 1.3's longer header reads too.
TEST(glyphDefinitionsMarkGlyphSetsByVersion) {
    auto fields = everyKindOfGlyph();
    fields.minorVersion = 0;
    CHECK(GdefFont(test::gdefTable(fields)).read().markGlyphSets.empty());
    fields.minorVersion = 3;
    CHECK_EQUAL(GdefFont(test::gdefTable(fields)).read().markGlyphSets.size(), 2u);
}

// No GDEF, or a GDEF of null offsets: no glyph listed, no sets, nothing skipped by any flag.
TEST(glyphDefinitionsWithoutGdef) {
    for (const auto& gdef : {std::optional<test::FontTable>(), std::optional(test::gdefTable({.minorVersion = 2}))}) {
        const GdefFont font(gdef);
        const text::GlyphDefinitions definitions = font.read();
        CHECK_EQUAL(definitions.glyphClasses.classOf(1), 0);
        CHECK_EQUAL(definitions.markAttachClasses.classOf(1), 0);
        CHECK(definitions.markGlyphSets.empty());
        CHECK_EQUAL(skipped(definitions, 0xFF1E, 3), "");
    }
}

// The header cut short of version 1.0's 12 bytes, or 1.2's 14; a major version but 1; a class definition past the
// table or broken; a MarkGlyphSets table of format but 1, its offsets past the table, a set's Coverage past the table
// or broken.
TEST(glyphDefinitionsRefusals) {
    auto cut = test::gdefTable({});
    cut.bytes.resize(11);
    CHECK_EQUAL(refusalOf(cut), "BadGdef");
    auto cut12 = test::gdefTable({.minorVersion = 2});
    cut12.bytes.resize(13);
    CHECK_EQUAL(refusalOf(cut12), "BadGdef");
    CHECK_EQUAL(refusalOf({.glyphClassDef = test::classDefFormat1(1, {1}), .majorVersion = 2}), "BadGdef");
    auto past = test::gdefTable({.glyphClassDef = test::classDefFormat1(1, {1})});
    past.bytes.resize(13);
    CHECK_EQUAL(refusalOf(past), "BadClassDef");
    auto offsetPastEnd = test::gdefTable({});
    offsetPastEnd.bytes[5] = 40;
    CHECK_EQUAL(refusalOf(offsetPastEnd), "BadClassDef");
    CHECK_EQUAL(refusalOf({.markAttachClassDef = test::classDefFormat2({{.startGlyph = 2, .endGlyph = 1}})}),
                "BadClassDef");

    CHECK_EQUAL(refusalOf(everyKindOfGlyph()), "read");
    // The MarkGlyphSets table starts after the header (14) and both class definitions (18 and 10 bytes).
    constexpr std::size_t setsAt = 14 + 18 + 10;
    auto format2 = test::gdefTable(everyKindOfGlyph());
    format2.bytes[setsAt + 1] = 2;
    CHECK_EQUAL(refusalOf(format2), "BadGdef");
    auto countPastEnd = test::gdefTable(everyKindOfGlyph());
    countPastEnd.bytes[setsAt + 3] = 200;
    CHECK_EQUAL(refusalOf(countPastEnd), "BadGdef");
    auto setPastEnd = test::gdefTable(everyKindOfGlyph());
    setPastEnd.bytes[setsAt + 6] = 1;
    CHECK_EQUAL(refusalOf(setPastEnd), "BadCoverage");
    auto brokenSet = everyKindOfGlyph();
    brokenSet.markGlyphSets = {{test::coverageFormat1({4, 3})}};
    CHECK_EQUAL(refusalOf(brokenSet), "BadCoverage");
}

// Each flag skips its class alone; IGNORE_MARKS skips every mark, above a filtering set; a filtering set skips the
// marks it does not hold, above an attachment class, every mark for a set past the sets; an attachment class skips
// marks of other classes, those of none included. Components and unlisted glyphs are never skipped.
TEST(glyphDefinitionsSkips) {
    const GdefFont font(test::gdefTable(everyKindOfGlyph()));
    const text::GlyphDefinitions definitions = font.read();
    CHECK_EQUAL(skipped(definitions, 0), "");
    CHECK_EQUAL(skipped(definitions, text::lookupFlag::rightToLeft), "");
    CHECK_EQUAL(skipped(definitions, text::lookupFlag::ignoreBaseGlyphs), "1");
    CHECK_EQUAL(skipped(definitions, text::lookupFlag::ignoreLigatures), "2");
    CHECK_EQUAL(skipped(definitions, text::lookupFlag::ignoreMarks), "346");
    CHECK_EQUAL(skipped(definitions, text::lookupFlag::ignoreMarks | text::lookupFlag::useMarkFilteringSet, 0), "346");
    CHECK_EQUAL(skipped(definitions, text::lookupFlag::ignoreMarks | 0x0100), "346");
    CHECK_EQUAL(skipped(definitions, text::lookupFlag::useMarkFilteringSet, 0), "46");
    CHECK_EQUAL(skipped(definitions, text::lookupFlag::useMarkFilteringSet, 1), "3");
    CHECK_EQUAL(skipped(definitions, text::lookupFlag::useMarkFilteringSet, 2), "346");
    CHECK_EQUAL(skipped(definitions, text::lookupFlag::useMarkFilteringSet | 0x0200, 0), "46");
    CHECK_EQUAL(skipped(definitions, 0x0100), "46");
    CHECK_EQUAL(skipped(definitions, 0x0200), "36");
    CHECK_EQUAL(skipped(definitions, 0xFF1E, 1), "12346");
}

// Every DejaVu Sans glyph's class matches fontTools'; glyphs GDEF does not list are 0.
TEST(glyphDefinitionsDejaVuSansEveryGlyph) {
    const GdefFont font(test::readFontBytes(test::dejaVuSans));
    const text::GlyphDefinitions definitions = font.read();
    const test::FontDump dump = test::readFontDump(test::dejaVuSans);
    const auto& dumped = dump.glyphClasses();
    std::size_t listed = 0;
    for (std::uint32_t glyph = 0; glyph < font.font().maxp.numGlyphs; ++glyph) {
        const auto found = dumped.find(static_cast<std::uint16_t>(glyph));
        const std::uint16_t expected = found == dumped.end() ? 0 : found->second;
        listed += expected != 0;
        CHECK_EQUAL(definitions.glyphClasses.classOf(static_cast<std::uint16_t>(glyph)), expected);
    }
    CHECK_EQUAL(listed, 6250u);
}
