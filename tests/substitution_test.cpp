#include "font_builder.h"
#include "harfbuzz_shaper.h"
#include "opened_font.h"
#include "shaper_comparison.h"
#include "test.h"

#include "text/layout_table.h"
#include "text/lookup_plan.h"
#include "text/shaper.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// GSUB's single and multiple substitutions as HarfBuzz runs them (apply_forward and SingleSubst, MultipleSubst in
// hb-ot-layout-gsubgpos.hh and OT/Layout/GSUB/): lookups in order, each over the whole run, the first subtable that
// applies deciding; advances and classes after; on fonts written by hand, each checked against HarfBuzz.

namespace {

using test::shaped;

// Glyph 1 is A, 2 is B, 3 is U+0301 COMBINING ACUTE ACCENT (Mn), 4 is U+200B ZERO WIDTH SPACE (default-ignorable),
// 5 is the space, 6 no character's; each glyph's advance is 100 plus its number, the em 1000 units.
constexpr std::uint16_t letterA = 1;
constexpr std::uint16_t letterB = 2;
constexpr std::uint16_t acute = 3;
constexpr std::uint16_t zeroWidthSpace = 4;
constexpr std::uint16_t space = 5;
constexpr std::uint16_t unmapped = 6;
constexpr std::uint16_t glyphCount = 7;

// GSUB's lookup types (https://learn.microsoft.com/en-us/typography/opentype/spec/gsub#table-organization).
constexpr std::uint16_t single = 1;
constexpr std::uint16_t multiple = 2;
constexpr std::uint16_t extension = 7;

struct SubstitutionFontTables {
    std::vector<test::LayoutLookup> lookups = {};
    // The feature listing every lookup.
    std::string feature = "ccmp";
    std::optional<test::FontTable> gdef = std::nullopt;
    std::optional<test::FontTable> kern = std::nullopt;
};

test::OpenedFont substitutionFont(const SubstitutionFontTables& fields) {
    auto tables = test::fontWithGlyphs(std::vector<std::vector<std::uint8_t>>(glyphCount));
    tables =
        test::withTable(tables, test::cmapTable({{.subtable = test::format4Subtable({
                                                      {.startCode = 0x20, .endCode = 0x20, .idDelta = 5 - 0x20},
                                                      {.startCode = 0x41, .endCode = 0x42, .idDelta = 1 - 0x41},
                                                      {.startCode = 0x301, .endCode = 0x301, .idDelta = 3 - 0x301},
                                                      {.startCode = 0x200B, .endCode = 0x200B, .idDelta = 4 - 0x200B},
                                                      {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                                  })}}));
    std::vector<std::uint16_t> lookupIndices;
    for (std::uint16_t index = 0; index < fields.lookups.size(); ++index) {
        lookupIndices.push_back(index);
    }
    tables = test::withTable(tables, test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}},
                                                       {{.tag = fields.feature, .lookups = lookupIndices}},
                                                       fields.lookups, "GSUB"));
    for (const auto& table : {fields.gdef, fields.kern}) {
        if (table) {
            tables = test::withTable(tables, *table);
        }
    }
    return test::OpenedFont(test::fontFile(tables));
}

text::Shaper substitutingShaper(const test::OpenedFont& font) {
    return font.latinShaper(text::latinSubstitutionFeatures);
}

// Where our shaping with Latin's substitutions first differs from HarfBuzz's with the same, "" when it does not.
// Offsets are left out: without GPOS, HarfBuzz places marks by its fallback (roadmap piece 5).
std::string differenceFromHarfBuzz(text::Shaper& shaper, const test::OpenedFont& font, std::u16string_view run) {
    return test::differenceFromHarfBuzz(shaper, font.bytes, 0, run, test::Offsets::Skipped, test::latinSubstitutions);
}

test::LayoutLookup singleLookup(std::vector<std::uint16_t> covered, std::int16_t delta, std::uint16_t flag = 0) {
    return {
        .type = single, .flag = flag, .subtables = {test::singleSubstFormat1(test::coverageFormat1(covered), delta)}};
}

test::LayoutLookup multipleLookup(std::uint16_t covered, const std::vector<std::uint16_t>& sequence) {
    return {.type = multiple, .subtables = {test::multipleSubstFormat1(test::coverageFormat1({covered}), {sequence})}};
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

} // namespace

// Format 1 adds its delta to each covered glyph, and the advance is the new glyph's: A becomes B, 102 wide.
TEST(singleSubstitutionAddsDelta) {
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({letterA}, 1)}});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = letterB, .cluster = 0, .xAdvance = 102}));
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = letterB, .cluster = 1, .xAdvance = 102}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"AB"), "");
}

// Format 2 gives each covered glyph its substitute by Coverage Index.
TEST(singleSubstitutionListsSubstitutes) {
    const auto subtable = test::singleSubstFormat2(test::coverageFormat1({letterA, letterB}), {unmapped, letterA});
    const test::OpenedFont font = substitutionFont({.lookups = {{.type = single, .subtables = {subtable}}}});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    CHECK(glyphsOf(glyphs) == (std::vector<std::uint16_t>{unmapped, letterA}));
    REQUIRE(glyphs.size() == 2);
    CHECK_EQUAL(glyphs[0].xAdvance, 106);
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"AB"), "");
}

// Behind an Extension lookup (type 7), the subtable it points to runs.
TEST(singleSubstitutionBehindExtension) {
    const auto subtable = test::singleSubstFormat1(test::coverageFormat1({letterA}), 1);
    const test::LayoutLookup lookup = {.type = extension, .subtables = {test::extensionSubtable(single, subtable)}};
    const test::OpenedFont font = substitutionFont({.lookups = {lookup}});
    text::Shaper shaper = substitutingShaper(font);
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterB}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"A"), "");
}

// A delta landing past the font's glyphs is not made, where HarfBuzz would give that glyph: nothing downstream need
// guard against a glyph the font lacks (rule 9).
TEST(singleSubstitutionPastGlyphsNotMade) {
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({letterA}, glyphCount)}});
    text::Shaper shaper = substitutingShaper(font);
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterA}));
}

// One glyph becomes its sequence, each keeping its cluster; the mark among them keeps A's class, a base glyph when the
// font has no GDEF classes, so it keeps its advance.
TEST(multipleSubstitutionSplitsGlyph) {
    const test::OpenedFont font = substitutionFont({.lookups = {multipleLookup(letterA, {letterB, acute, letterB})}});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    CHECK(glyphsOf(glyphs) == (std::vector<std::uint16_t>{letterB, acute, letterB, letterB}));
    CHECK(clustersOf(glyphs) == (std::vector<std::uint32_t>{0, 0, 0, 1}));
    REQUIRE(glyphs.size() == 4);
    CHECK_EQUAL(glyphs[1].xAdvance, 103);
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"AB"), "");
}

// A sequence of one replaces the glyph in place.
TEST(multipleSubstitutionOfOne) {
    const test::OpenedFont font = substitutionFont({.lookups = {multipleLookup(letterA, {unmapped})}});
    text::Shaper shaper = substitutingShaper(font);
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{unmapped}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"A"), "");
}

// An empty sequence deletes the glyph, as Uniscribe and HarfBuzz allow (delete_glyph): a cluster left with no glyph
// joins the next glyph's at the run's start, else just goes; one with glyphs left keeps them.
TEST(multipleSubstitutionDeletes) {
    const test::OpenedFont font = substitutionFont({.lookups = {multipleLookup(letterA, {})}});
    text::Shaper shaper = substitutingShaper(font);
    const auto first = shaped(shaper, std::u16string_view(u"ABB"));
    CHECK(glyphsOf(first) == (std::vector<std::uint16_t>{letterB, letterB}));
    CHECK(clustersOf(first) == (std::vector<std::uint32_t>{0, 2}));
    const auto last = shaped(shaper, std::u16string_view(u"BA"));
    CHECK(glyphsOf(last) == (std::vector<std::uint16_t>{letterB}));
    CHECK(clustersOf(last) == (std::vector<std::uint32_t>{0}));
    const auto middle = shaped(shaper, std::u16string_view(u"BAB"));
    CHECK(clustersOf(middle) == (std::vector<std::uint32_t>{0, 2}));
    const auto withMark = shaped(shaper, std::u16string_view(u"BÁB"));
    CHECK(clustersOf(withMark) == (std::vector<std::uint32_t>{0, 1, 3}));
    for (std::u16string_view run : {u"ABB", u"BA", u"BAB", u"BÁB", u"ÁB", u"A"}) {
        CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, run), "");
    }
}

// Each lookup runs over the whole run before the next: A to B, then B to the unmapped glyph.
TEST(substitutionLookupsRunInOrder) {
    const auto toUnmapped = test::singleSubstFormat2(test::coverageFormat1({letterB}), {unmapped});
    const test::OpenedFont font =
        substitutionFont({.lookups = {singleLookup({letterA}, 1), {.type = single, .subtables = {toUnmapped}}}});
    text::Shaper shaper = substitutingShaper(font);
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"AB"))) == (std::vector<std::uint16_t>{unmapped, unmapped}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"AB"), "");
}

// A pass moves past what it made, never rereading it: A to A A stops there.
TEST(substitutionPassSkipsItsOutput) {
    const test::OpenedFont font = substitutionFont({.lookups = {multipleLookup(letterA, {letterA, letterA})}});
    text::Shaper shaper = substitutingShaper(font);
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterA, letterA}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"A"), "");
}

// Of a lookup's subtables, the first that covers the glyph decides.
TEST(substitutionFirstSubtableWins) {
    const auto toB = test::singleSubstFormat1(test::coverageFormat1({letterA}), 1);
    const auto toUnmapped = test::singleSubstFormat2(test::coverageFormat1({letterA, letterB}), {unmapped, unmapped});
    const test::OpenedFont font = substitutionFont({.lookups = {{.type = single, .subtables = {toB, toUnmapped}}}});
    text::Shaper shaper = substitutingShaper(font);
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"AB"))) == (std::vector<std::uint16_t>{letterB, unmapped}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"AB"), "");
}

// A lookup's flag skips glyphs as kerning's does: one ignoring marks leaves the acute alone.
TEST(substitutionSkipsByFlag) {
    const test::OpenedFont ignoring =
        substitutionFont({.lookups = {singleLookup({acute}, 3, text::lookupFlag::ignoreMarks)}});
    text::Shaper skipping = substitutingShaper(ignoring);
    CHECK(glyphsOf(shaped(skipping, std::u16string_view(u"Á"))) == (std::vector<std::uint16_t>{letterA, acute}));
    CHECK_EQUAL(differenceFromHarfBuzz(skipping, ignoring, u"Á"), "");
    const test::OpenedFont plain = substitutionFont({.lookups = {singleLookup({acute}, 3)}});
    text::Shaper substituting = substitutingShaper(plain);
    CHECK(glyphsOf(shaped(substituting, std::u16string_view(u"Á"))) == (std::vector<std::uint16_t>{letterA, unmapped}));
    CHECK_EQUAL(differenceFromHarfBuzz(substituting, plain, u"Á"), "");
}

// With GDEF's classes, a new glyph takes its own (_set_glyph_class): A made the unmapped glyph, a mark there, is
// zeroed.
TEST(substitutionTakesGdefClass) {
    const auto gdef = test::gdefTable({.glyphClassDef = test::classDefFormat1(letterA, {1, 1, 3, 1, 1, 3})});
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({letterA}, 5)}, .gdef = gdef});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string_view(u"BA"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = unmapped, .cluster = 1, .xAdvance = 0, .xOffset = -106}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"BA"), "");
}

// Without, a glyph keeps the class it had: A made the acute stays a base glyph, the acute made B stays a mark (one
// pass, so neither is substituted again).
TEST(substitutionKeepsClassWithoutGdef) {
    const auto swap = test::singleSubstFormat2(test::coverageFormat1({letterA, acute}), {acute, letterB});
    const test::OpenedFont font = substitutionFont({.lookups = {{.type = single, .subtables = {swap}}}});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string_view(u"Á"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = acute, .cluster = 0, .xAdvance = 103}));
    CHECK_EQUAL(glyphs[1].glyph, letterB);
    CHECK_EQUAL(glyphs[1].xAdvance, 0);
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"Á"), "");
}

// A default-ignorable a lookup substituted is drawn as its new glyph, no longer hidden
// (_hb_glyph_info_is_default_ignorable asks it was not substituted).
TEST(substitutedDefaultIgnorableShown) {
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({zeroWidthSpace}, -2)}});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string_view(u"A​"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = letterB, .cluster = 1, .xAdvance = 102}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"A​"), "");
}

// A space the font lacks keeps its width by its kind whatever glyph it becomes: U+2003 EM SPACE, drawn as the space
// then substituted, is an em wide.
TEST(substitutedFallbackSpaceKeepsWidth) {
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({space}, 1)}});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string_view(u" "));
    REQUIRE(glyphs.size() == 1);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = unmapped, .cluster = 0, .xAdvance = 1000}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u" "), "");
}

// Kerning reads the glyphs substitution made: the kern table's pair of the unmapped glyph and B.
TEST(kerningAfterSubstitution) {
    const auto kern = test::kernTable({{.pairs = {{.left = unmapped, .right = letterB, .value = -40}}}});
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({letterA}, 5)}, .kern = kern});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    REQUIRE(glyphs.size() == 2);
    CHECK_EQUAL(glyphs[0].xAdvance, 106 - 20);
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font, u"AB"), "");
}

// Only the features the shaper is given run: none with none, and a feature Latin's list lacks never.
TEST(substitutionRunsFeaturesGiven) {
    const test::OpenedFont ccmp = substitutionFont({.lookups = {singleLookup({letterA}, 1)}});
    text::Shaper kerningOnly = ccmp.latinShaper();
    CHECK(glyphsOf(shaped(kerningOnly, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterA}));
    CHECK_EQUAL(test::differenceFromHarfBuzz(kerningOnly, ccmp.bytes, 0, u"A"), "");
    const test::OpenedFont smcp = substitutionFont({.lookups = {singleLookup({letterA}, 1)}, .feature = "smcp"});
    text::Shaper latin = substitutingShaper(smcp);
    CHECK(glyphsOf(shaped(latin, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterA}));
    CHECK_EQUAL(differenceFromHarfBuzz(latin, smcp, u"A"), "");
}

// A ligature lookup (type 4) is passed over until ligatures are made (roadmap piece 3c); the rest run.
TEST(substitutionPassesOverTypesNotRead) {
    const test::LayoutLookup ligatures = {.type = 4, .subtables = {{0, 1, 0, 6, 0, 0, 0, 1, 0, 1, 0, 1}}};
    const test::OpenedFont font = substitutionFont({.lookups = {ligatures, singleLookup({letterA}, 1)}});
    text::Shaper shaper = substitutingShaper(font);
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterB}));
}

// A broken lookup is dropped alone, as kerning's (docs/research/KERNING.md): format 2 listing fewer substitutes than
// it covers, a substitute or sequence glyph past the font's glyphs, a Sequence outside the table or cut short, fewer
// Sequences than it covers, an unknown format.
TEST(brokenSubstitutionLookupDropped) {
    const auto aToB = singleLookup({letterA}, 1);
    std::vector<std::uint8_t> sequenceOutside = test::multipleSubstFormat1(test::coverageFormat1({letterB}), {{1}});
    sequenceOutside[6] = 0xFF;
    // The Sequence's offset at the subtable's last byte, so its glyphCount runs past the end of GSUB: the broken
    // lookups come last, as a subtable's view runs to the end of its table.
    std::vector<std::uint8_t> sequenceCut = test::multipleSubstFormat1(test::coverageFormat1({letterB}), {{1}});
    sequenceCut[7] = static_cast<std::uint8_t>(sequenceCut.size() - 1);
    const std::array<test::LayoutLookup, 7> broken = {{
        {.type = single,
         .subtables = {test::singleSubstFormat2(test::coverageFormat1({letterA, letterB}), {unmapped})}},
        {.type = single, .subtables = {test::singleSubstFormat2(test::coverageFormat1({letterB}), {glyphCount})}},
        multipleLookup(letterB, {letterA, glyphCount}),
        {.type = multiple, .subtables = {sequenceOutside}},
        {.type = multiple, .subtables = {sequenceCut}},
        {.type = multiple, .subtables = {test::multipleSubstFormat1(test::coverageFormat1({letterB}), {})}},
        {.type = single, .subtables = {{0, 3, 0, 6, 0, 0, 0, 1, 0, 1, 0, 2}}},
    }};
    for (const test::LayoutLookup& lookup : broken) {
        const test::OpenedFont font = substitutionFont({.lookups = {aToB, lookup}});
        text::Shaper shaper = substitutingShaper(font);
        CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"AB"))) == (std::vector<std::uint16_t>{letterB, letterB}));
    }
}

// HarfBuzz's cap on a run's growth (HB_BUFFER_MAX_LEN_FACTOR, HB_BUFFER_MAX_LEN_MIN): 512 glyphs a character, at
// least 65536. 64 A's each made 1024 reach the cap exactly and are made, then substituted again.
TEST(substitutionGrowsToCap) {
    const test::OpenedFont font = substitutionFont(
        {.lookups = {multipleLookup(letterA, std::vector<std::uint16_t>(1024, letterA)), singleLookup({letterA}, 1)}});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string(64, u'A'));
    REQUIRE(glyphs.size() == 65536);
    CHECK_EQUAL(glyphs.back().glyph, letterB);
    CHECK_EQUAL(glyphs.back().cluster, 63u);
}

// The cap grows with the run past 128 characters: 129 A's may become 129 x 512, not 129 x 513.
TEST(substitutionCapGrowsWithRun) {
    const test::OpenedFont atCap =
        substitutionFont({.lookups = {multipleLookup(letterA, std::vector<std::uint16_t>(512, letterA))}});
    text::Shaper reaching = substitutingShaper(atCap);
    CHECK_EQUAL(shaped(reaching, std::u16string(129, u'A')).size(), 129u * 512u);
    const test::OpenedFont pastCap =
        substitutionFont({.lookups = {multipleLookup(letterA, std::vector<std::uint16_t>(513, letterA))}});
    text::Shaper passing = substitutingShaper(pastCap);
    CHECK_EQUAL(shaped(passing, std::u16string(129, u'A')).size(), 129u);
}

// A lookup that would pass the cap is undone whole, and no later lookup runs: one glyph more than the cap leaves the
// A's as they were.
TEST(substitutionPastCapUndone) {
    const test::OpenedFont font = substitutionFont(
        {.lookups = {multipleLookup(letterA, std::vector<std::uint16_t>(1025, letterA)), singleLookup({letterA}, 1)}});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string(64, u'A'));
    CHECK(glyphsOf(glyphs) == std::vector<std::uint16_t>(64, letterA));
}

// Undone means as before the lookup, clusters too: A deleted at the run's start would give its cluster forward to the
// B after it, but the B's then pass the cap, so the B keeps its own.
TEST(substitutionPastCapKeepsClusters) {
    const auto deleteA = test::multipleSubstFormat1(test::coverageFormat1({letterA}), {{}});
    const auto growB =
        test::multipleSubstFormat1(test::coverageFormat1({letterB}), {std::vector<std::uint16_t>(1000, letterB)});
    const test::OpenedFont font = substitutionFont({.lookups = {{.type = multiple, .subtables = {deleteA, growB}}}});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, u"A" + std::u16string(66, u'B'));
    REQUIRE(glyphs.size() == 67);
    CHECK_EQUAL(glyphs[0].glyph, letterA);
    CHECK_EQUAL(glyphs[1].cluster, 1u);
}
