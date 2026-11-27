#include "font_builder.h"
#include "gsub_font.h"
#include "shaper_comparison.h"
#include "test.h"

#include "text/layout_table.h"
#include "text/shaper.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// GSUB's ligatures as HarfBuzz makes them (LigatureSubstFormat1, match_input and ligate_input in
// hb-ot-layout-gsubgpos.hh): the first ligature of a set that matches wins; the components after the first are
// matched past glyphs the lookup's flag skips and past default-ignorables, but ZWNJ and the hidden ones (CGJ where it
// keeps marks apart, Mongolian free variation selectors, tags) block; the ligature's clusters merge. On fonts written
// by hand, each checked against HarfBuzz.

namespace {

using test::clustersOf;
using test::differenceWithSubstitutions;
using test::glyphsOf;
using test::shaped;
using test::substitutingShaper;

// Glyphs 1 to 11 are these characters; 12 to 17 no character's, the ligatures.
constexpr std::uint16_t letterF = 1;
constexpr std::uint16_t letterI = 2;
constexpr std::uint16_t letterL = 3;
constexpr std::uint16_t acute = 4;      // U+0301, class 230
constexpr std::uint16_t graveBelow = 5; // U+0316, class 220
constexpr std::uint16_t space = 9;
constexpr std::uint16_t letterA = 11;
constexpr std::uint16_t ligatureFi = 12;
constexpr std::uint16_t ligatureFfi = 13;
constexpr std::uint16_t ligatureFf = 14;
constexpr std::uint16_t ligatureOfMarks = 15;
constexpr std::uint16_t ligatureSpaceA = 16;
constexpr std::uint16_t ligatureLong = 17;
constexpr std::uint16_t glyphCount = 18;

test::OpenedFont ligatureFont(std::vector<test::LayoutLookup> lookups) {
    return test::gsubFont({
        .characters = {U'f', U'i', U'l', 0x0301, 0x0316, 0x200D, 0x200C, 0x034F, U' ', 0x200B, U'A'},
        .extraGlyphs = 6,
        .lookups = std::move(lookups),
    });
}

test::LayoutLookup ligatures(std::uint16_t first, std::vector<test::LigatureEntry> set, std::uint16_t flag = 0) {
    return {.type = test::gsubType::ligature,
            .flag = flag,
            .subtables = {test::ligatureSubstFormat1(test::coverageFormat1({first}), {std::move(set)})}};
}

// f i to fi.
test::LayoutLookup fiLigature(std::uint16_t flag = 0) {
    return ligatures(letterF, {{.glyph = ligatureFi, .laterComponents = {letterI}}}, flag);
}

} // namespace

// The components become one glyph, its advance its own, its cluster the first character's.
TEST(ligatureJoinsComponents) {
    const test::OpenedFont font = ligatureFont({fiLigature()});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string_view(u"Afi"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = ligatureFi, .cluster = 1, .xAdvance = 112}));
    for (std::u16string_view run : {u"fi", u"Afi", u"fif", u"ffii", u"f", u"i"}) {
        CHECK_EQUAL(differenceWithSubstitutions(shaper, font, run), "");
    }
}

// A set's ligatures are tried in the font's order, the first that matches winning: ffi before ff, so ffi is one glyph;
// ff before ffi, so ffi is ff then i.
TEST(ligatureFirstInSetWins) {
    const test::LigatureEntry ffi = {.glyph = ligatureFfi, .laterComponents = {letterF, letterI}};
    const test::LigatureEntry ff = {.glyph = ligatureFf, .laterComponents = {letterF}};
    const test::OpenedFont longerFirst = ligatureFont({ligatures(letterF, {ffi, ff})});
    text::Shaper longer = substitutingShaper(longerFirst);
    CHECK(glyphsOf(shaped(longer, std::u16string_view(u"ffi"))) == (std::vector<std::uint16_t>{ligatureFfi}));
    CHECK(glyphsOf(shaped(longer, std::u16string_view(u"ffl"))) == (std::vector<std::uint16_t>{ligatureFf, letterL}));
    const test::OpenedFont shorterFirst = ligatureFont({ligatures(letterF, {ff, ffi})});
    text::Shaper shorter = substitutingShaper(shorterFirst);
    CHECK(glyphsOf(shaped(shorter, std::u16string_view(u"ffi"))) == (std::vector<std::uint16_t>{ligatureFf, letterI}));
    for (std::u16string_view run : {u"ffi", u"ffl", u"fff", u"ff"}) {
        CHECK_EQUAL(differenceWithSubstitutions(longer, longerFirst, run), "");
        CHECK_EQUAL(differenceWithSubstitutions(shorter, shorterFirst, run), "");
    }
}

// The ligature's cluster takes in the glyphs after it of its last component's cluster (merge_clusters): the acute
// joined to i's cluster ends in fi's.
TEST(ligatureMergesClusters) {
    const test::OpenedFont font = ligatureFont({fiLigature()});
    text::Shaper shaper = substitutingShaper(font);
    const auto glyphs = shaped(shaper, std::u16string_view(u"fi\u0301A"));
    CHECK(glyphsOf(glyphs) == (std::vector<std::uint16_t>{ligatureFi, acute, letterA}));
    CHECK(clustersOf(glyphs) == (std::vector<std::uint32_t>{0, 0, 3}));
    CHECK_EQUAL(differenceWithSubstitutions(shaper, font, u"fi\u0301A"), "");
}

// Default-ignorables between components are passed over, ZWJ among them, and stay after the ligature in its cluster;
// ZWNJ blocks, as it is there to stop ligatures.
TEST(ligatureAcrossDefaultIgnorables) {
    const test::OpenedFont font = ligatureFont({fiLigature()});
    text::Shaper shaper = substitutingShaper(font);
    const auto joined = shaped(shaper, std::u16string_view(u"f\u200Di"));
    CHECK(glyphsOf(joined) == (std::vector<std::uint16_t>{ligatureFi, space}));
    CHECK(clustersOf(joined) == (std::vector<std::uint32_t>{0, 0}));
    CHECK_EQUAL(glyphsOf(shaped(shaper, std::u16string_view(u"f\u200Bi"))).front(), ligatureFi);
    CHECK_EQUAL(glyphsOf(shaped(shaper, std::u16string_view(u"f\u200Ci"))).front(), letterF);
    for (std::u16string_view run : {u"f\u200Di", u"f\u200Bi", u"f\u200Ci", u"f\u200D\u200Bi"}) {
        CHECK_EQUAL(differenceWithSubstitutions(shaper, font, run), "");
    }
}

// A lookup ignoring marks ligates across the acute, which stays after the ligature; one that does not is blocked by it.
TEST(ligatureAcrossSkippedMarks) {
    const test::OpenedFont ignoring = ligatureFont({fiLigature(text::lookupFlag::ignoreMarks)});
    text::Shaper skipping = substitutingShaper(ignoring);
    const auto glyphs = shaped(skipping, std::u16string_view(u"f\u0301i"));
    CHECK(glyphsOf(glyphs) == (std::vector<std::uint16_t>{ligatureFi, acute}));
    CHECK(clustersOf(glyphs) == (std::vector<std::uint32_t>{0, 0}));
    CHECK_EQUAL(differenceWithSubstitutions(skipping, ignoring, u"f\u0301i"), "");
    const test::OpenedFont plain = ligatureFont({fiLigature()});
    text::Shaper blocked = substitutingShaper(plain);
    CHECK_EQUAL(glyphsOf(shaped(blocked, std::u16string_view(u"f\u0301i"))).front(), letterF);
    CHECK_EQUAL(differenceWithSubstitutions(blocked, plain, u"f\u0301i"), "");
    // A glyph the flag skips starts no ligature either: the acute, under a lookup ignoring marks.
    const test::OpenedFont markFirst = ligatureFont(
        {ligatures(acute, {{.glyph = ligatureOfMarks, .laterComponents = {letterA}}}, text::lookupFlag::ignoreMarks)});
    text::Shaper markStarting = substitutingShaper(markFirst);
    CHECK(glyphsOf(shaped(markStarting, std::u16string_view(u"A\u0301A"))) ==
          (std::vector<std::uint16_t>{letterA, acute, letterA}));
    CHECK_EQUAL(differenceWithSubstitutions(markStarting, markFirst, u"A\u0301A"), "");
}

// CGJ is passed over between letters, but blocks where it keeps marks from reordering: between an acute (230) and a
// grave below (220), not between the grave below and an acute.
TEST(ligatureAndGraphemeJoiner) {
    const test::OpenedFont letters = ligatureFont({fiLigature()});
    text::Shaper betweenLetters = substitutingShaper(letters);
    CHECK_EQUAL(glyphsOf(shaped(betweenLetters, std::u16string_view(u"f\u034Fi"))).front(), ligatureFi);
    CHECK_EQUAL(differenceWithSubstitutions(betweenLetters, letters, u"f\u034Fi"), "");
    const test::OpenedFont marks = ligatureFont({
        ligatures(acute, {{.glyph = ligatureOfMarks, .laterComponents = {graveBelow}}}),
        ligatures(graveBelow, {{.glyph = ligatureOfMarks, .laterComponents = {acute}}}),
    });
    text::Shaper betweenMarks = substitutingShaper(marks);
    CHECK(glyphsOf(shaped(betweenMarks, std::u16string_view(u"A\u0301\u034F\u0316"))).size() == 4);
    CHECK(glyphsOf(shaped(betweenMarks, std::u16string_view(u"A\u0316\u034F\u0301"))).size() == 3);
    for (std::u16string_view run : {u"A\u0301\u034F\u0316", u"A\u0316\u034F\u0301", u"\u034Fi", u"f\u034F"}) {
        CHECK_EQUAL(differenceWithSubstitutions(betweenMarks, marks, run), "");
    }
    // Two marks of one class, and a mark before a letter: nothing to reorder, so CGJ is passed over.
    const test::OpenedFont repeated = ligatureFont({
        ligatures(acute, {{.glyph = ligatureOfMarks, .laterComponents = {acute}},
                          {.glyph = ligatureFi, .laterComponents = {letterI}}}),
    });
    text::Shaper passing = substitutingShaper(repeated);
    CHECK(glyphsOf(shaped(passing, std::u16string_view(u"A\u0301\u034F\u0301"))).size() == 3);
    CHECK(glyphsOf(shaped(passing, std::u16string_view(u"A\u0301\u034Fi"))).size() == 3);
    // The acute and i ligate to a glyph HarfBuzz classes a ligature, and so keeps its advance: compared with
    // classes after ligatures (roadmap 3c4).
    CHECK_EQUAL(differenceWithSubstitutions(passing, repeated, u"A\u0301\u034F\u0301"), "");
}

// A tag character, default-ignorable but hidden, blocks; here the font has no glyph for it.
TEST(ligatureBlockedByTag) {
    const test::OpenedFont font = ligatureFont({fiLigature()});
    text::Shaper shaper = substitutingShaper(font);
    CHECK_EQUAL(glyphsOf(shaped(shaper, std::u16string_view(u"f\U000E0041i"))).front(), letterF);
    CHECK_EQUAL(differenceWithSubstitutions(shaper, font, u"f\U000E0041i"), "");
}

// A ligature of one component replaces its glyph in place (Ligature::apply's special case); a ligature made from a
// fallback space has its own advance, not the space's kind's: U+2003, which the font lacks, and A.
TEST(ligatureOfOneAndOfFallbackSpace) {
    const test::OpenedFont one = ligatureFont({ligatures(letterA, {{.glyph = ligatureFi}})});
    text::Shaper inPlace = substitutingShaper(one);
    CHECK(glyphsOf(shaped(inPlace, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{ligatureFi}));
    CHECK_EQUAL(differenceWithSubstitutions(inPlace, one, u"A"), "");
    // Not ligated, a fallback space replaced so keeps its width by its kind, an em.
    const test::OpenedFont spaceOfOne = ligatureFont({ligatures(space, {{.glyph = ligatureSpaceA}})});
    text::Shaper spaceInPlace = substitutingShaper(spaceOfOne);
    const auto emSpace = shaped(spaceInPlace, std::u16string_view(u"\u2003"));
    REQUIRE(emSpace.size() == 1);
    CHECK(emSpace[0] == (text::ShapedGlyph{.glyph = ligatureSpaceA, .cluster = 0, .xAdvance = 1000}));
    CHECK_EQUAL(differenceWithSubstitutions(spaceInPlace, spaceOfOne, u"\u2003"), "");
    const test::OpenedFont spaceFont =
        ligatureFont({ligatures(space, {{.glyph = ligatureSpaceA, .laterComponents = {letterA}}})});
    text::Shaper spaces = substitutingShaper(spaceFont);
    const auto glyphs = shaped(spaces, std::u16string_view(u"\u2003A"));
    REQUIRE(glyphs.size() == 1);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = ligatureSpaceA, .cluster = 0, .xAdvance = 116}));
    CHECK_EQUAL(differenceWithSubstitutions(spaces, spaceFont, u"\u2003A"), "");
}

// HarfBuzz matches at most HB_MAX_CONTEXT_LENGTH components, 64: 64 f's ligate, 65 do not.
TEST(ligatureOfAtMost64Components) {
    const test::OpenedFont font = ligatureFont({
        ligatures(letterF, {{.glyph = ligatureLong, .laterComponents = std::vector<std::uint16_t>(64, letterF)},
                            {.glyph = ligatureFfi, .laterComponents = std::vector<std::uint16_t>(63, letterF)}}),
    });
    text::Shaper shaper = substitutingShaper(font);
    CHECK_EQUAL(glyphsOf(shaped(shaper, std::u16string(65, u'f'))).front(), ligatureFfi);
    CHECK_EQUAL(differenceWithSubstitutions(shaper, font, std::u16string(65, u'f')), "");
}

// A ligature longer than what is left of the run, or of no components, matches nothing.
TEST(ligatureNeedsItsComponents) {
    const test::OpenedFont font = ligatureFont({
        ligatures(letterF, {{.glyph = ligatureFfi, .laterComponents = {letterF, letterI}},
                            {.glyph = ligatureFf, .laterComponents = {}, .componentCount = 0}}),
    });
    text::Shaper shaper = substitutingShaper(font);
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"ff"))) == (std::vector<std::uint16_t>{letterF, letterF}));
    CHECK_EQUAL(differenceWithSubstitutions(shaper, font, u"ff"), "");
}

// A broken ligature subtable drops its lookup alone: fewer sets than it covers, a ligature glyph past the font's, a
// Ligature outside the table, components cut short (the broken lookup last, as a subtable's view runs to the end of
// GSUB).
TEST(brokenLigatureLookupDropped) {
    const test::LayoutLookup fToA = {.type = test::gsubType::single,
                                     .subtables = {test::singleSubstFormat1(test::coverageFormat1({letterF}), 10)}};
    std::vector<std::uint8_t> ligatureOutside = test::ligatureSubstFormat1(
        test::coverageFormat1({letterI}), {{{.glyph = ligatureFi, .laterComponents = {letterI}}}});
    // The set's first Ligature offset, after the header (8 bytes), the Coverage (6) and the set's count.
    ligatureOutside[16] = 0xFF;
    const std::array<std::vector<std::uint8_t>, 4> broken = {{
        test::ligatureSubstFormat1(test::coverageFormat1({letterI, letterL}),
                                   {{{.glyph = ligatureFi, .laterComponents = {letterI}}}}),
        test::ligatureSubstFormat1(test::coverageFormat1({letterI}),
                                   {{{.glyph = glyphCount, .laterComponents = {letterI}}}}),
        ligatureOutside,
        test::ligatureSubstFormat1(test::coverageFormat1({letterI}),
                                   {{{.glyph = ligatureFi, .laterComponents = {letterI}, .componentCount = 40}}}),
    }};
    for (const std::vector<std::uint8_t>& subtable : broken) {
        const test::OpenedFont font = ligatureFont({fToA, {.type = test::gsubType::ligature, .subtables = {subtable}}});
        text::Shaper shaper = substitutingShaper(font);
        CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"fii"))) ==
              (std::vector<std::uint16_t>{letterA, letterI, letterI}));
    }
}
