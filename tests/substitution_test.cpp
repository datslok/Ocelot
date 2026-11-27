#include "font_builder.h"
#include "gsub_font.h"
#include "harfbuzz_shaper.h"
#include "opened_font.h"
#include "shaper_comparison.h"
#include "test.h"

#include "text/layout_table.h"
#include "text/lookup_plan.h"
#include "text/shaper.h"
#include "text/substitution_pass.h"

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

using test::clustersOf;
using test::differenceWithoutOffsets;
using test::digestOf;
using test::glyphsOf;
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

using test::gsubType::extension;
using test::gsubType::multiple;
using test::gsubType::single;

struct SubstitutionFontTables {
    std::vector<test::LayoutLookup> lookups = {};
    // The feature listing every lookup.
    std::string feature = "ccmp";
    std::optional<test::FontTable> gdef = std::nullopt;
    std::optional<test::FontTable> kern = std::nullopt;
};

test::OpenedFont substitutionFont(const SubstitutionFontTables& fields) {
    return test::gsubFont({
        .characters = {U'A', U'B', 0x0301, 0x200B, U' '},
        .extraGlyphs = 1,
        .lookups = fields.lookups,
        .feature = fields.feature,
        .gdef = fields.gdef,
        .kern = fields.kern,
    });
}

test::LayoutLookup singleLookup(std::vector<std::uint16_t> covered, std::int16_t delta, std::uint16_t flag = 0) {
    return {
        .type = single, .flag = flag, .subtables = {test::singleSubstFormat1(test::coverageFormat1(covered), delta)}};
}

test::LayoutLookup multipleLookup(std::uint16_t covered, const std::vector<std::uint16_t>& sequence) {
    return {.type = multiple, .subtables = {test::multipleSubstFormat1(test::coverageFormat1({covered}), {sequence})}};
}

} // namespace

// Format 1 adds its delta to each covered glyph, and the advance is the new glyph's: A becomes B, 102 wide.
TEST(singleSubstitutionAddsDelta) {
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({letterA}, 1)}});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = letterB, .cluster = 0, .xAdvance = 102}));
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = letterB, .cluster = 1, .xAdvance = 102}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"AB"), "");
}

// Format 2 gives each covered glyph its substitute by Coverage Index.
TEST(singleSubstitutionListsSubstitutes) {
    const auto subtable = test::singleSubstFormat2(test::coverageFormat1({letterA, letterB}), {unmapped, letterA});
    const test::OpenedFont font = substitutionFont({.lookups = {{.type = single, .subtables = {subtable}}}});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    CHECK(glyphsOf(glyphs) == (std::vector<std::uint16_t>{unmapped, letterA}));
    REQUIRE(glyphs.size() == 2);
    CHECK_EQUAL(glyphs[0].xAdvance, 106);
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"AB"), "");
}

// Behind an Extension lookup (type 7), the subtable it points to runs.
TEST(singleSubstitutionBehindExtension) {
    const auto subtable = test::singleSubstFormat1(test::coverageFormat1({letterA}), 1);
    const test::LayoutLookup lookup = {.type = extension, .subtables = {test::extensionSubtable(single, subtable)}};
    const test::OpenedFont font = substitutionFont({.lookups = {lookup}});
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterB}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"A"), "");
}

// A delta landing past the font's glyphs is not made, where HarfBuzz would give that glyph: nothing downstream need
// guard against a glyph the font lacks (rule 9).
TEST(singleSubstitutionPastGlyphsNotMade) {
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({letterA}, glyphCount)}});
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterA}));
}

// One glyph becomes its sequence, each keeping its cluster; the mark among them keeps A's class, a base glyph when the
// font has no GDEF classes, so it keeps its advance.
TEST(multipleSubstitutionSplitsGlyph) {
    const test::OpenedFont font = substitutionFont({.lookups = {multipleLookup(letterA, {letterB, acute, letterB})}});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    CHECK(glyphsOf(glyphs) == (std::vector<std::uint16_t>{letterB, acute, letterB, letterB}));
    CHECK(clustersOf(glyphs) == (std::vector<std::uint32_t>{0, 0, 0, 1}));
    REQUIRE(glyphs.size() == 4);
    CHECK_EQUAL(glyphs[1].xAdvance, 103);
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"AB"), "");
}

// A sequence of one replaces the glyph in place.
TEST(multipleSubstitutionOfOne) {
    const test::OpenedFont font = substitutionFont({.lookups = {multipleLookup(letterA, {unmapped})}});
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{unmapped}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"A"), "");
}

// An empty sequence deletes the glyph, as Uniscribe and HarfBuzz allow (delete_glyph): a cluster left with no glyph
// joins the next glyph's at the run's start, else just goes; one with glyphs left keeps them.
TEST(multipleSubstitutionDeletes) {
    const test::OpenedFont font = substitutionFont({.lookups = {multipleLookup(letterA, {})}});
    text::Shaper shaper = font.latinShaper();
    const auto first = shaped(shaper, std::u16string_view(u"ABB"));
    CHECK(glyphsOf(first) == (std::vector<std::uint16_t>{letterB, letterB}));
    CHECK(clustersOf(first) == (std::vector<std::uint32_t>{0, 2}));
    const auto last = shaped(shaper, std::u16string_view(u"BA"));
    CHECK(glyphsOf(last) == (std::vector<std::uint16_t>{letterB}));
    CHECK(clustersOf(last) == (std::vector<std::uint32_t>{0}));
    const auto middle = shaped(shaper, std::u16string_view(u"BAB"));
    CHECK(clustersOf(middle) == (std::vector<std::uint32_t>{0, 2}));
    const auto withMark = shaped(shaper, std::u16string_view(u"BA\u0301B"));
    CHECK(clustersOf(withMark) == (std::vector<std::uint32_t>{0, 1, 3}));
    for (std::u16string_view run : {u"ABB", u"BA", u"BAB", u"BA\u0301B", u"A\u0301B", u"A"}) {
        CHECK_EQUAL(differenceWithoutOffsets(shaper, font, run), "");
    }
}

// Each lookup runs over the whole run before the next: A to B, then B to the unmapped glyph.
TEST(substitutionLookupsRunInOrder) {
    const auto toUnmapped = test::singleSubstFormat2(test::coverageFormat1({letterB}), {unmapped});
    const test::OpenedFont font =
        substitutionFont({.lookups = {singleLookup({letterA}, 1), {.type = single, .subtables = {toUnmapped}}}});
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"AB"))) == (std::vector<std::uint16_t>{unmapped, unmapped}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"AB"), "");
}

// A lookup sees glyphs an earlier one made, though the run started without them: A to B, then B to the unmapped glyph,
// in a run of A alone (the run's digest made again after each pass).
TEST(substitutionSeesGlyphsAnEarlierLookupMade) {
    const auto toUnmapped = test::singleSubstFormat2(test::coverageFormat1({letterB}), {unmapped});
    const test::OpenedFont font =
        substitutionFont({.lookups = {singleLookup({letterA}, 1), {.type = single, .subtables = {toUnmapped}}}});
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{unmapped}));
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"AA"))) == (std::vector<std::uint16_t>{unmapped, unmapped}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"A"), "");
}

// A lookup's digest joins its subtables': it may start at A or B, the two subtables', not at the space; it may apply
// in a run holding either, not in one of spaces or an empty one.
TEST(substitutionLookupDigest) {
    const auto toUnmapped = test::singleSubstFormat2(test::coverageFormat1({letterB}), {unmapped});
    const auto aToB = test::singleSubstFormat1(test::coverageFormat1({letterA}), 1);
    const test::OpenedFont font = substitutionFont({.lookups = {{.type = single, .subtables = {aToB, toUnmapped}}}});
    const text::SubstitutionLookup lookup = test::lookupOf(font, 0);
    CHECK(lookup.mayStartAt(letterA));
    CHECK(lookup.mayStartAt(letterB));
    CHECK(!lookup.mayStartAt(space));
    CHECK(lookup.mayApplyIn(digestOf({space, letterA})));
    CHECK(lookup.mayApplyIn(digestOf({letterB})));
    CHECK(!lookup.mayApplyIn(digestOf({space})));
    CHECK(!lookup.mayApplyIn(digestOf({})));
}

// A pass moves past what it made, never rereading it: A to A A stops there.
TEST(substitutionPassSkipsItsOutput) {
    const test::OpenedFont font = substitutionFont({.lookups = {multipleLookup(letterA, {letterA, letterA})}});
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterA, letterA}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"A"), "");
}

// Of a lookup's subtables, the first that covers the glyph decides.
TEST(substitutionFirstSubtableWins) {
    const auto toB = test::singleSubstFormat1(test::coverageFormat1({letterA}), 1);
    const auto toUnmapped = test::singleSubstFormat2(test::coverageFormat1({letterA, letterB}), {unmapped, unmapped});
    const test::OpenedFont font = substitutionFont({.lookups = {{.type = single, .subtables = {toB, toUnmapped}}}});
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"AB"))) == (std::vector<std::uint16_t>{letterB, unmapped}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"AB"), "");
}

// A lookup's flag skips glyphs as kerning's does: one ignoring marks leaves the acute alone.
TEST(substitutionSkipsByFlag) {
    const test::OpenedFont ignoring =
        substitutionFont({.lookups = {singleLookup({acute}, 3, text::lookupFlag::ignoreMarks)}});
    text::Shaper skipping = ignoring.latinShaper();
    CHECK(glyphsOf(shaped(skipping, std::u16string_view(u"A\u0301"))) == (std::vector<std::uint16_t>{letterA, acute}));
    CHECK_EQUAL(differenceWithoutOffsets(skipping, ignoring, u"A\u0301"), "");
    const test::OpenedFont plain = substitutionFont({.lookups = {singleLookup({acute}, 3)}});
    text::Shaper substituting = plain.latinShaper();
    CHECK(glyphsOf(shaped(substituting, std::u16string_view(u"A\u0301"))) ==
          (std::vector<std::uint16_t>{letterA, unmapped}));
    CHECK_EQUAL(differenceWithoutOffsets(substituting, plain, u"A\u0301"), "");
}

// Applied at a glyph, as a contextual rule's record applies it, a lookup replaces a mark its flag skips: the flag
// governs its pass, not the glyph it is applied at (GSUB's "not the current glyph"; recurse checks no property).
TEST(substitutionAppliedAtSkippedGlyph) {
    const test::OpenedFont font =
        substitutionFont({.lookups = {singleLookup({acute}, 3, text::lookupFlag::ignoreMarks)}});
    const text::SubstitutionLookup lookup = test::lookupOf(font, 0);
    const text::GlyphDefinitions definitions;
    text::LigatureIds ids;
    text::ApplyContext context = {.definitions = definitions, .ids = ids, .cap = 100};
    text::GlyphBuffer buffer;
    buffer.glyphs() = {{.glyph = acute, .properties = {.glyphClass = text::GlyphClass::Mark}}};
    buffer.startPass();
    text::pass(lookup, buffer, context);
    CHECK_EQUAL(buffer.written().front().glyph, acute);
    buffer.startPass();
    CHECK(text::applyAt(lookup, buffer, context));
    CHECK_EQUAL(buffer.written().front().glyph, unmapped);
    CHECK_EQUAL(buffer.at(), 1u);
}

// With GDEF's classes, a new glyph takes its own (_set_glyph_class): A made the unmapped glyph, a mark there, is
// zeroed.
TEST(substitutionTakesGdefClass) {
    const auto gdef = test::gdefTable({.glyphClassDef = test::classDefFormat1(letterA, {1, 1, 3, 1, 1, 3})});
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({letterA}, 5)}, .gdef = gdef});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"BA"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = unmapped, .cluster = 1, .xAdvance = 0, .xOffset = -106}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"BA"), "");
}

// Without, a glyph keeps the class it had: A made the acute stays a base glyph, the acute made B stays a mark (one
// pass, so neither is substituted again).
TEST(substitutionKeepsClassWithoutGdef) {
    const auto swap = test::singleSubstFormat2(test::coverageFormat1({letterA, acute}), {acute, letterB});
    const test::OpenedFont font = substitutionFont({.lookups = {{.type = single, .subtables = {swap}}}});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"A\u0301"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = acute, .cluster = 0, .xAdvance = 103}));
    CHECK_EQUAL(glyphs[1].glyph, letterB);
    CHECK_EQUAL(glyphs[1].xAdvance, 0);
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"A\u0301"), "");
}

// A default-ignorable a lookup substituted is drawn as its new glyph, no longer hidden
// (_hb_glyph_info_is_default_ignorable asks it was not substituted).
TEST(substitutedDefaultIgnorableShown) {
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({zeroWidthSpace}, -2)}});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"A\u200B"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = letterB, .cluster = 1, .xAdvance = 102}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"A\u200B"), "");
}

// A space the font lacks keeps its width by its kind whatever glyph it becomes: U+2003 EM SPACE, drawn as the space
// then substituted, is an em wide.
TEST(substitutedFallbackSpaceKeepsWidth) {
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({space}, 1)}});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"\u2003"));
    REQUIRE(glyphs.size() == 1);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = unmapped, .cluster = 0, .xAdvance = 1000}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"\u2003"), "");
}

// Kerning reads the glyphs substitution made: the kern table's pair of the unmapped glyph and B.
TEST(kerningAfterSubstitution) {
    const auto kern = test::kernTable({{.pairs = {{.left = unmapped, .right = letterB, .value = -40}}}});
    const test::OpenedFont font = substitutionFont({.lookups = {singleLookup({letterA}, 5)}, .kern = kern});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    REQUIRE(glyphs.size() == 2);
    CHECK_EQUAL(glyphs[0].xAdvance, 106 - 20);
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"AB"), "");
}

// Only the features the shaper is given run: none with none, and a feature Latin's list lacks never.
TEST(substitutionRunsFeaturesGiven) {
    const test::OpenedFont ccmp = substitutionFont({.lookups = {singleLookup({letterA}, 1)}});
    text::Shaper kerningOnly = ccmp.latinShaper({});
    CHECK(glyphsOf(shaped(kerningOnly, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterA}));
    CHECK_EQUAL(
        test::differenceFromHarfBuzz(kerningOnly, ccmp.bytes, 0, u"A", test::Offsets::Compared, test::kerningOnly), "");
    const test::OpenedFont smcp = substitutionFont({.lookups = {singleLookup({letterA}, 1)}, .feature = "smcp"});
    text::Shaper latin = smcp.latinShaper();
    CHECK(glyphsOf(shaped(latin, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{letterA}));
    CHECK_EQUAL(differenceWithoutOffsets(latin, smcp, u"A"), "");
}

// A chained contextual lookup (type 6) is passed over until contextual substitutions are made (roadmap piece 4), its
// subtable never read; the rest run.
TEST(substitutionPassesOverTypesNotRead) {
    const test::LayoutLookup contextual = {.type = 6, .subtables = {{0, 1, 0, 6, 0, 0, 0, 1, 0, 1, 0, 1}}};
    const test::OpenedFont font = substitutionFont({.lookups = {contextual, singleLookup({letterA}, 1)}});
    text::Shaper shaper = font.latinShaper();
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
        text::Shaper shaper = font.latinShaper();
        CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"AB"))) == (std::vector<std::uint16_t>{letterB, letterB}));
    }
}

// HarfBuzz's cap on a run's growth (HB_BUFFER_MAX_LEN_FACTOR, HB_BUFFER_MAX_LEN_MIN): 512 glyphs a character, at
// least 65536. 64 A's each made 1024 reach the cap exactly and are made, then substituted again.
TEST(substitutionGrowsToCap) {
    const test::OpenedFont font = substitutionFont(
        {.lookups = {multipleLookup(letterA, std::vector<std::uint16_t>(1024, letterA)), singleLookup({letterA}, 1)}});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string(64, u'A'));
    REQUIRE(glyphs.size() == 65536);
    CHECK_EQUAL(glyphs.back().glyph, letterB);
    CHECK_EQUAL(glyphs.back().cluster, 63u);
}

// The cap grows with the run past 128 characters: 129 A's may become 129 x 512, not 129 x 513.
TEST(substitutionCapGrowsWithRun) {
    const test::OpenedFont atCap =
        substitutionFont({.lookups = {multipleLookup(letterA, std::vector<std::uint16_t>(512, letterA))}});
    text::Shaper reaching = atCap.latinShaper();
    CHECK_EQUAL(shaped(reaching, std::u16string(129, u'A')).size(), 129u * 512u);
    const test::OpenedFont pastCap =
        substitutionFont({.lookups = {multipleLookup(letterA, std::vector<std::uint16_t>(513, letterA))}});
    text::Shaper passing = pastCap.latinShaper();
    CHECK_EQUAL(shaped(passing, std::u16string(129, u'A')).size(), 129u);
}

// A glyph written as it is counts too: 64 A's grown to the cap of 65,536 with a B left over pass it, so the lookup is
// undone.
TEST(substitutionCapCountsGlyphsKept) {
    const test::OpenedFont font =
        substitutionFont({.lookups = {multipleLookup(letterA, std::vector<std::uint16_t>(1024, letterA))}});
    text::Shaper shaper = font.latinShaper();
    CHECK_EQUAL(shaped(shaper, std::u16string(64, u'A') + u"B").size(), 65u);
}

// A lookup that would pass the cap is undone whole, and no later lookup runs: one glyph more than the cap leaves the
// A's as they were.
TEST(substitutionPastCapUndone) {
    const test::OpenedFont font = substitutionFont(
        {.lookups = {multipleLookup(letterA, std::vector<std::uint16_t>(1025, letterA)), singleLookup({letterA}, 1)}});
    text::Shaper shaper = font.latinShaper();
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
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, u"A" + std::u16string(66, u'B'));
    REQUIRE(glyphs.size() == 67);
    CHECK_EQUAL(glyphs[0].glyph, letterA);
    CHECK_EQUAL(glyphs[1].cluster, 1u);
}
