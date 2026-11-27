#include "font_builder.h"
#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/font.h"
#include "text/layout_table.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// GPOS's lists: every DejaVu Sans script's kern lookups and each such lookup's type, flag and subtables against
// fontTools' dump; then language systems, the first feature of a tag winning, extensions followed, and each refusal,
// on tables written by hand.

namespace {

constexpr std::uint32_t kern = text::tagOf("kern");

std::string_view refusalOf(const std::expected<text::LayoutTable, text::FontError>& table) {
    return table ? "read" : text::nameOf(table.error());
}

std::string_view refusalOf(const std::expected<text::Lookup, text::FontError>& lookup) {
    return lookup ? "read" : text::nameOf(lookup.error());
}

// A font of the minimal tables and this GPOS, kept with its bytes, which the table read from it views.
class GposFont {
public:
    explicit GposFont(test::FontTable gpos) : bytes(test::fontFile(test::withTable(test::minimalFont(), gpos))) {}
    explicit GposFont(std::vector<std::uint8_t> fontBytes) : bytes(std::move(fontBytes)) {}
    GposFont(const GposFont&) = delete;
    GposFont& operator=(const GposFont&) = delete;

    std::expected<text::LayoutTable, text::FontError> gpos() const {
        const auto font = text::openFont(base::ByteView(bytes));
        if (!font) {
            throw std::runtime_error(std::format("font refused: {}", text::nameOf(font.error())));
        }
        return text::readGpos(*font);
    }

    // The table, which must read.
    text::LayoutTable read() const {
        const auto table = gpos();
        REQUIRE(table.has_value());
        return *table;
    }

private:
    std::vector<std::uint8_t> bytes;
};

// The lookups of the first feature of this tag in the script's language system for the language (0 for none).
std::vector<std::uint16_t> lookupsOf(const text::LayoutTable& table, std::string_view script, std::uint32_t feature,
                                     std::string_view language = "") {
    const text::LanguageSystem system =
        table.languageSystem(text::tagOf(script), language.empty() ? 0 : text::tagOf(language));
    const auto index = table.featureIndex(system, feature);
    return index ? table.featureLookups(*index) : std::vector<std::uint16_t>{};
}

std::vector<test::LayoutLookup> plainLookups(std::size_t count) {
    return std::vector<test::LayoutLookup>(count, test::LayoutLookup{.subtables = {{0, 1}}});
}

// One lookup holding these subtables, of this type.
test::FontTable oneLookup(std::uint16_t type, const std::vector<std::vector<std::uint8_t>>& subtables) {
    return test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}}, {{.tag = "kern", .lookups = {0}}},
                             {{.type = type, .subtables = subtables}});
}

} // namespace

// Every script fontTools lists, its kern lookups the same; each such lookup's type (an extension's own), flag and
// subtable count the same; a script DejaVu does not list has none.
TEST(layoutTableDejaVuSansKernLookups) {
    const GposFont font(test::readFontBytes(test::dejaVuSans));
    const text::LayoutTable gpos = font.read();
    const test::FontDump dump = test::readFontDump(test::dejaVuSans);
    for (const auto& [tag, lookups] : dump.kernScripts()) {
        auto found = lookupsOf(gpos, tag, kern);
        std::ranges::sort(found);
        CHECK(found == lookups);
    }
    for (const auto& [index, dumped] : dump.kernLookups()) {
        const auto lookup = gpos.lookup(index);
        REQUIRE(lookup.has_value());
        CHECK_EQUAL(lookup->type, dumped.type);
        CHECK_EQUAL(lookup->flag, dumped.flag);
        CHECK_EQUAL(lookup->subtables.size(), std::size_t{dumped.subtables});
    }
    CHECK(lookupsOf(gpos, "zzzz", kern).empty());
    CHECK_EQUAL(gpos.lookupCount(), 16);
}

// A language system's first feature of the tag wins, its lookups in its own order; other features left out; a script
// without a default language system, or not listed, has none.
TEST(layoutTableFirstFeatureWins) {
    const GposFont font(test::layoutTable(
        {
            {.tag = "latn", .defaultFeatures = {{0, 1, 2}}},
            {.tag = "DFLT", .defaultFeatures = {{2}}},
            {.tag = "cyrl"},
        },
        {{.tag = "kern", .lookups = {3, 1}}, {.tag = "mark", .lookups = {0}}, {.tag = "kern", .lookups = {1, 2}}},
        plainLookups(4)));
    const text::LayoutTable gpos = font.read();
    CHECK(lookupsOf(gpos, "latn", kern) == (std::vector<std::uint16_t>{3, 1}));
    CHECK(lookupsOf(gpos, "latn", text::tagOf("mark")) == (std::vector<std::uint16_t>{0}));
    CHECK(lookupsOf(gpos, "DFLT", kern) == (std::vector<std::uint16_t>{1, 2}));
    CHECK(lookupsOf(gpos, "cyrl", kern).empty());
    CHECK(lookupsOf(gpos, "grek", kern).empty());
    CHECK_EQUAL(gpos.lookupCount(), 4);
}

// A script is listed whatever its features, even with no default language system.
TEST(layoutTableHasScript) {
    const GposFont font(
        test::layoutTable({{.tag = "latn", .defaultFeatures = std::vector<std::uint16_t>{}}, {.tag = "cyrl"}}, {}, {}));
    const text::LayoutTable gpos = font.read();
    CHECK(gpos.hasScript(text::tagOf("latn")));
    CHECK(gpos.hasScript(text::tagOf("cyrl")));
    CHECK(!gpos.hasScript(text::tagOf("grek")));
    CHECK(!gpos.hasScript(text::tagOf("DFLT")));
}

// A script's default language system has a feature of the tag, even one of no lookups; not another script's, nor one
// it does not list, nor any for a script without a default language system or not listed.
TEST(layoutTableHasFeature) {
    const GposFont font(test::layoutTable(
        {{.tag = "latn", .defaultFeatures = {{0}}}, {.tag = "cyrl", .defaultFeatures = {{1}}}, {.tag = "grek"}},
        {{.tag = "kern", .lookups = {}}, {.tag = "mark", .lookups = {0}}}, plainLookups(1)));
    const text::LayoutTable gpos = font.read();
    const auto has = [&](std::string_view script, std::uint32_t feature) {
        return gpos.featureIndex(gpos.languageSystem(text::tagOf(script), 0), feature).has_value();
    };
    CHECK(has("latn", kern));
    CHECK(!has("latn", text::tagOf("mark")));
    CHECK(has("cyrl", text::tagOf("mark")));
    CHECK(!has("cyrl", kern));
    CHECK(!has("grek", kern));
    CHECK(!has("arab", kern));
}

// The first record of a tag listed twice decides.
TEST(layoutTableFirstScriptRecordWins) {
    const GposFont font(
        test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}, {.tag = "latn", .defaultFeatures = {{1}}}},
                          {{.tag = "kern", .lookups = {0}}, {.tag = "kern", .lookups = {1}}}, plainLookups(2)));
    CHECK(lookupsOf(font.read(), "latn", kern) == (std::vector<std::uint16_t>{0}));
}

// The language system asked for, else the one tagged dflt, else the default; none for a script without any, or not
// listed. Each keeps its required feature.
TEST(layoutTableLanguageSystems) {
    const GposFont font(test::layoutTable(
        {
            {.tag = "latn",
             .defaultFeatures = {{0}},
             .languages = {{.tag = "ROM ", .features = {1}, .requiredFeature = 2}, {.tag = "TRK ", .features = {2}}}},
            {.tag = "cyrl",
             .defaultFeatures = {{0}},
             .defaultRequiredFeature = 1,
             .languages = {{.tag = "dflt", .features = {2}}}},
            {.tag = "grek", .languages = {{.tag = "ELL ", .features = {1}}}},
        },
        {{.tag = "kern", .lookups = {0}}, {.tag = "kern", .lookups = {1}}, {.tag = "kern", .lookups = {2}}},
        plainLookups(3)));
    const text::LayoutTable gpos = font.read();
    CHECK(lookupsOf(gpos, "latn", kern) == (std::vector<std::uint16_t>{0}));
    CHECK(lookupsOf(gpos, "latn", kern, "ROM ") == (std::vector<std::uint16_t>{1}));
    CHECK(lookupsOf(gpos, "latn", kern, "TRK ") == (std::vector<std::uint16_t>{2}));
    CHECK(lookupsOf(gpos, "latn", kern, "DEU ") == (std::vector<std::uint16_t>{0}));
    CHECK(lookupsOf(gpos, "cyrl", kern) == (std::vector<std::uint16_t>{2}));
    CHECK(lookupsOf(gpos, "cyrl", kern, "SRB ") == (std::vector<std::uint16_t>{2}));
    CHECK(lookupsOf(gpos, "grek", kern, "ELL ") == (std::vector<std::uint16_t>{1}));
    CHECK(lookupsOf(gpos, "grek", kern).empty());
    CHECK(lookupsOf(gpos, "arab", kern, "ARA ").empty());
    CHECK(gpos.languageSystem(text::tagOf("latn"), text::tagOf("ROM ")).requiredFeature() == 2);
    CHECK(!gpos.languageSystem(text::tagOf("latn"), 0).requiredFeature().has_value());
    CHECK(!gpos.languageSystem(text::tagOf("cyrl"), 0).requiredFeature().has_value());
    CHECK_EQUAL(gpos.featureTag(2), kern);
}

// The script asked for, else DFLT, dflt and latn in that order, as HarfBuzz.
TEST(layoutTableChosenScript) {
    const auto chosen = [](const std::vector<std::string>& tags, std::string_view asked) {
        std::vector<test::LayoutScript> scripts;
        for (const std::string& tag : tags) {
            scripts.push_back({.tag = tag});
        }
        const GposFont font(test::layoutTable(scripts, {}, {}));
        const auto script = font.read().chosenScript(text::tagOf(asked));
        return script ? *script : 0;
    };
    CHECK_EQUAL(chosen({"cyrl", "latn"}, "cyrl"), text::tagOf("cyrl"));
    CHECK_EQUAL(chosen({"latn", "dflt", "DFLT"}, "grek"), text::tagOf("DFLT"));
    CHECK_EQUAL(chosen({"latn", "dflt"}, "grek"), text::tagOf("dflt"));
    CHECK_EQUAL(chosen({"latn"}, "grek"), text::tagOf("latn"));
    CHECK_EQUAL(chosen({"cyrl"}, "grek"), 0u);
}

namespace {

// A latn kern feature of lookup 0, and these variations of it; lookups 1 to 3 its alternates'.
text::LayoutTable variedTable(const std::vector<test::LayoutVariation>& variations, std::vector<std::uint8_t>& bytes) {
    const auto table = test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}}, {{.tag = "kern", .lookups = {0}}},
                                         plainLookups(4), "GPOS", variations);
    bytes = test::fontFile(test::withTable(test::minimalFont(), table));
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    const auto gpos = text::readGpos(*font);
    REQUIRE(gpos.has_value());
    return *gpos;
}

std::vector<std::uint16_t> variedLookups(const std::vector<test::LayoutVariation>& variations) {
    std::vector<std::uint8_t> bytes;
    return lookupsOf(variedTable(variations, bytes), "latn", kern);
}

} // namespace

// The first record whose conditions hold at the default instance (every axis at 0) substitutes the feature: a range
// holding 0 does, one not holding it does not, an empty set does; a condition of another format never holds.
TEST(layoutTableFeatureVariationsAtDefault) {
    using Variation = test::LayoutVariation;
    const Variation positive = {.conditions = {{.minimum = 1, .maximum = 16384}},
                                .substitutions = {{.feature = 0, .lookups = {1}}}};
    const Variation spanning = {.conditions = {{.axis = 1, .minimum = -100, .maximum = 100}},
                                .substitutions = {{.feature = 0, .lookups = {2}}}};
    const Variation always = {.substitutions = {{.feature = 0, .lookups = {3}}}};
    const Variation otherFormat = {.conditions = {{.format = 2}}, .substitutions = {{.feature = 0, .lookups = {1}}}};
    CHECK(variedLookups({positive}) == (std::vector<std::uint16_t>{0}));
    CHECK(variedLookups({positive, spanning}) == (std::vector<std::uint16_t>{2}));
    CHECK(variedLookups({spanning, always}) == (std::vector<std::uint16_t>{2}));
    CHECK(variedLookups({always}) == (std::vector<std::uint16_t>{3}));
    CHECK(variedLookups({otherFormat}) == (std::vector<std::uint16_t>{0}));
    const Variation edges = {.conditions = {{.minimum = 0, .maximum = 0}, {.axis = 2, .minimum = -1, .maximum = 0}},
                             .substitutions = {{.feature = 0, .lookups = {1, 3}}}};
    CHECK(variedLookups({edges}) == (std::vector<std::uint16_t>{1, 3}));
}

// A broken FeatureVariations reads as none, the table kept: a substitution naming a feature past the FeatureList, or
// a lookup past the LookupList, or its offset past the table.
TEST(layoutTableBrokenFeatureVariationsReadAsNone) {
    using Variation = test::LayoutVariation;
    CHECK(variedLookups({{.substitutions = {{.feature = 1, .lookups = {1}}}}}) == (std::vector<std::uint16_t>{0}));
    CHECK(variedLookups({{.substitutions = {{.feature = 0, .lookups = {4}}}}}) == (std::vector<std::uint16_t>{0}));
    auto table =
        test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}}, {{.tag = "kern", .lookups = {0}}},
                          plainLookups(4), "GPOS", {Variation{.substitutions = {{.feature = 0, .lookups = {1}}}}});
    table.bytes[10] = 0x7F;
    const GposFont font(table);
    CHECK(lookupsOf(font.read(), "latn", kern) == (std::vector<std::uint16_t>{0}));
    auto cut = table;
    cut.bytes.resize(12);
    CHECK_EQUAL(refusalOf(GposFont(cut).gpos()), "BadLayoutTable");
}

// A lookup's type, flag and subtables, each a view from its own start; the mark filtering set when the flag says so.
TEST(layoutTableLookupFields) {
    const GposFont font(test::layoutTable({}, {},
                                          {
                                              {.type = 2, .flag = 8, .subtables = {{0, 1, 0xAA}, {0, 2, 0xBB}}},
                                              {.type = 2, .flag = 0x18, .subtables = {{0, 1}}, .markFilteringSet = 7},
                                          }));
    const text::LayoutTable gpos = font.read();
    const auto first = gpos.lookup(0);
    REQUIRE(first.has_value());
    CHECK_EQUAL(first->type, 2);
    CHECK_EQUAL(first->flag, 8);
    CHECK_EQUAL(first->markFilteringSet, 0);
    REQUIRE_EQUAL(first->subtables.size(), 2u);
    CHECK_EQUAL(first->subtables[0].u16(0), 1);
    CHECK_EQUAL(first->subtables[1].u16(0), 2);
    CHECK_EQUAL(first->subtables[1].u8(2), 0xBB);
    const auto second = gpos.lookup(1);
    REQUIRE(second.has_value());
    CHECK_EQUAL(second->markFilteringSet, 7);
    CHECK_EQUAL(second->subtables[0].u16(0), 1);
}

// An extension lookup reads as the type it points to, each subtable the one its 32-bit offset names.
TEST(layoutTableFollowsExtensions) {
    const GposFont font(oneLookup(9, {test::extensionSubtable(2, {0, 1, 0xAA}), test::extensionSubtable(2, {0, 2})}));
    const auto lookup = font.read().lookup(0);
    REQUIRE(lookup.has_value());
    CHECK_EQUAL(lookup->type, 2);
    REQUIRE_EQUAL(lookup->subtables.size(), 2u);
    CHECK_EQUAL(lookup->subtables[0].u16(0), 1);
    CHECK_EQUAL(lookup->subtables[0].u8(2), 0xAA);
    CHECK_EQUAL(lookup->subtables[1].u16(0), 2);
}

// An extension of format but 1, of the extension type itself, of two types, or pointing past the table.
TEST(layoutTableRefusesBrokenExtensions) {
    auto badFormat = test::extensionSubtable(2, {0, 1});
    badFormat[1] = 2;
    CHECK_EQUAL(refusalOf(GposFont(oneLookup(9, {badFormat})).read().lookup(0)), "BadLookup");
    CHECK_EQUAL(refusalOf(GposFont(oneLookup(9, {test::extensionSubtable(9, {0, 1})})).read().lookup(0)), "BadLookup");
    const auto mixed = oneLookup(9, {test::extensionSubtable(2, {0, 1}), test::extensionSubtable(8, {0, 1})});
    CHECK_EQUAL(refusalOf(GposFont(mixed).read().lookup(0)), "BadLookup");
    auto farAway = test::extensionSubtable(2, {0, 1});
    farAway[4] = 0x7F;
    CHECK_EQUAL(refusalOf(GposFont(oneLookup(9, {farAway})).read().lookup(0)), "BadLookup");
    CHECK_EQUAL(refusalOf(GposFont(oneLookup(9, {test::extensionSubtable(2, {0, 1})})).read().lookup(0)), "read");
}

// A lookup cut short of its header, its subtable offsets or the mark filtering set its flag promises is refused
// alone: the table and its other lookups still read.
TEST(layoutTableRefusesBrokenLookups) {
    auto table = test::layoutTable({}, {}, {{.subtables = {{0, 1}}}, {.flag = 0x10}});
    const GposFont font(table);
    const text::LayoutTable gpos = font.read();
    CHECK_EQUAL(refusalOf(gpos.lookup(0)), "read");
    CHECK_EQUAL(refusalOf(gpos.lookup(1)), "BadLookup");
    for (std::size_t cut = 1; cut <= 6; ++cut) {
        auto shorter = table;
        shorter.bytes.resize(table.bytes.size() - cut);
        const GposFont cutFont(shorter);
        const auto cutTable = cutFont.gpos();
        REQUIRE(cutTable.has_value());
        CHECK_EQUAL(refusalOf(cutTable->lookup(1)), "BadLookup");
    }
}

// A lookup index past the list is the caller's bug.
TEST(layoutTableLookupPastListThrows) {
    const GposFont font(test::layoutTable({}, {}, plainLookups(1)));
    const text::LayoutTable gpos = font.read();
    bool threw = false;
    try {
        static_cast<void>(gpos.lookup(1));
    } catch (const std::out_of_range&) {
        threw = true;
    }
    CHECK(threw);
}

// The header cut short or of a major version but 1; a language system naming a feature past the FeatureList, or a
// feature a lookup past the LookupList.
TEST(layoutTableRefusals) {
    auto cut = test::layoutTable({}, {}, {});
    cut.bytes.resize(9);
    CHECK_EQUAL(refusalOf(GposFont(cut).gpos()), "BadLayoutTable");
    auto version2 = test::layoutTable({}, {}, {});
    version2.bytes[1] = 2;
    CHECK_EQUAL(refusalOf(GposFont(version2).gpos()), "BadLayoutTable");
    const auto pastFeatures = test::layoutTable({{.tag = "latn", .defaultFeatures = {{1}}}},
                                                {{.tag = "kern", .lookups = {0}}}, plainLookups(1));
    CHECK_EQUAL(refusalOf(GposFont(pastFeatures).gpos()), "BadLayoutTable");
    const auto pastLookups = test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}},
                                               {{.tag = "kern", .lookups = {1}}}, plainLookups(1));
    CHECK_EQUAL(refusalOf(GposFont(pastLookups).gpos()), "BadLayoutTable");
    const auto requiredPast =
        test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}, .defaultRequiredFeature = 1}},
                          {{.tag = "kern", .lookups = {0}}}, plainLookups(1));
    CHECK_EQUAL(refusalOf(GposFont(requiredPast).gpos()), "BadLayoutTable");
    const auto languagePast =
        test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}, .languages = {{.tag = "ROM ", .features = {1}}}}},
                          {{.tag = "kern", .lookups = {0}}}, plainLookups(1));
    CHECK_EQUAL(refusalOf(GposFont(languagePast).gpos()), "BadLayoutTable");
    const auto languageRequiredPast = test::layoutTable(
        {{.tag = "latn", .defaultFeatures = {{0}}, .languages = {{.tag = "ROM ", .requiredFeature = 3}}}},
        {{.tag = "kern", .lookups = {0}}}, plainLookups(1));
    CHECK_EQUAL(refusalOf(GposFont(languageRequiredPast).gpos()), "BadLayoutTable");
    CHECK_EQUAL(refusalOf(GposFont(test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}},
                                                     {{.tag = "kern", .lookups = {0}}}, plainLookups(1)))
                              .gpos()),
                "read");
}

// A Script table cut short of its 4-byte header, its record pointing at the table's last 1 or 3 bytes.
TEST(layoutTableRefusesScriptCutShort) {
    for (std::size_t left : {1u, 3u}) {
        auto table = test::layoutTable({{.tag = "latn"}}, {}, plainLookups(1));
        // The ScriptList starts at 10; its record's offset, from the list's start, after the count and the tag.
        const std::size_t offset = table.bytes.size() - left - 10;
        table.bytes[16] = static_cast<std::uint8_t>(offset >> 8);
        table.bytes[17] = static_cast<std::uint8_t>(offset);
        CHECK_EQUAL(refusalOf(GposFont(table).gpos()), "BadLayoutTable");
    }
}

// Null list offsets read as empty lists.
TEST(layoutTableNullListsAreEmpty) {
    test::ByteWriter header;
    header.u16(1).u16(0).u16(0).u16(0).u16(0);
    const GposFont font(test::FontTable{.tag = "GPOS", .bytes = header.bytes});
    const text::LayoutTable gpos = font.read();
    CHECK_EQUAL(gpos.lookupCount(), 0);
    CHECK(lookupsOf(gpos, "latn", kern).empty());
}

TEST(layoutTableWithoutGpos) {
    const GposFont font(test::fontFile(test::minimalFont()));
    CHECK_EQUAL(refusalOf(font.gpos()), "MissingTable");
}

// Cut at every length, the table is refused or reads, and every lookup of one that reads is read or refused: nothing
// throws.
TEST(layoutTableEveryCutNeverThrows) {
    const auto whole = test::layoutTable({{.tag = "latn",
                                           .defaultFeatures = {{0, 1}},
                                           .defaultRequiredFeature = 1,
                                           .languages = {{.tag = "ROM ", .features = {1}, .requiredFeature = 0}}},
                                          {.tag = "DFLT", .defaultFeatures = {{1}}}},
                                         {{.tag = "kern", .lookups = {0, 2}}, {.tag = "kern", .lookups = {1}}},
                                         {{.subtables = {{0, 1}}},
                                          {.flag = 0x10, .subtables = {{0, 2}}, .markFilteringSet = 3},
                                          {.type = 9, .subtables = {test::extensionSubtable(2, {0, 1})}}});
    std::size_t read = 0;
    for (std::size_t length = 0; length <= whole.bytes.size(); ++length) {
        auto cut = whole;
        cut.bytes.resize(length);
        const GposFont font(cut);
        const auto gpos = font.gpos();
        if (!gpos) {
            continue;
        }
        ++read;
        static_cast<void>(lookupsOf(*gpos, "latn", kern, "ROM "));
        for (std::uint16_t index = 0; index < gpos->lookupCount(); ++index) {
            static_cast<void>(gpos->lookup(index));
        }
    }
    CHECK(read > 0u);
}
