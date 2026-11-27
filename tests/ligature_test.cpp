#include "font_builder.h"
#include "gsub_font.h"
#include "shaper_comparison.h"
#include "test.h"

#include "text/layout_table.h"
#include "text/ligation.h"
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
using test::differenceWithoutOffsets;
using test::digestOf;
using test::glyphsOf;
using test::shaped;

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
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"Afi"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = ligatureFi, .cluster = 1, .xAdvance = 112}));
    for (std::u16string_view run : {u"fi", u"Afi", u"fif", u"ffii", u"f", u"i"}) {
        CHECK_EQUAL(differenceWithoutOffsets(shaper, font, run), "");
    }
}

// A set's ligatures are tried in the font's order, the first that matches winning: ffi before ff, so ffi is one glyph;
// ff before ffi, so ffi is ff then i.
TEST(ligatureFirstInSetWins) {
    const test::LigatureEntry ffi = {.glyph = ligatureFfi, .laterComponents = {letterF, letterI}};
    const test::LigatureEntry ff = {.glyph = ligatureFf, .laterComponents = {letterF}};
    const test::OpenedFont longerFirst = ligatureFont({ligatures(letterF, {ffi, ff})});
    text::Shaper longer = longerFirst.latinShaper();
    CHECK(glyphsOf(shaped(longer, std::u16string_view(u"ffi"))) == (std::vector<std::uint16_t>{ligatureFfi}));
    CHECK(glyphsOf(shaped(longer, std::u16string_view(u"ffl"))) == (std::vector<std::uint16_t>{ligatureFf, letterL}));
    const test::OpenedFont shorterFirst = ligatureFont({ligatures(letterF, {ff, ffi})});
    text::Shaper shorter = shorterFirst.latinShaper();
    CHECK(glyphsOf(shaped(shorter, std::u16string_view(u"ffi"))) == (std::vector<std::uint16_t>{ligatureFf, letterI}));
    for (std::u16string_view run : {u"ffi", u"ffl", u"fff", u"ff"}) {
        CHECK_EQUAL(differenceWithoutOffsets(longer, longerFirst, run), "");
        CHECK_EQUAL(differenceWithoutOffsets(shorter, shorterFirst, run), "");
    }
}

// The ligature's cluster takes in the glyphs after it of its last component's cluster (merge_clusters): the acute
// joined to i's cluster ends in fi's.
TEST(ligatureMergesClusters) {
    const test::OpenedFont font = ligatureFont({fiLigature()});
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"fi\u0301A"));
    CHECK(glyphsOf(glyphs) == (std::vector<std::uint16_t>{ligatureFi, acute, letterA}));
    CHECK(clustersOf(glyphs) == (std::vector<std::uint32_t>{0, 0, 3}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"fi\u0301A"), "");
}

// Default-ignorables between components are passed over, ZWJ among them, and stay after the ligature in its cluster;
// ZWNJ blocks, as it is there to stop ligatures.
TEST(ligatureAcrossDefaultIgnorables) {
    const test::OpenedFont font = ligatureFont({fiLigature()});
    text::Shaper shaper = font.latinShaper();
    const auto joined = shaped(shaper, std::u16string_view(u"f\u200Di"));
    CHECK(glyphsOf(joined) == (std::vector<std::uint16_t>{ligatureFi, space}));
    CHECK(clustersOf(joined) == (std::vector<std::uint32_t>{0, 0}));
    CHECK_EQUAL(glyphsOf(shaped(shaper, std::u16string_view(u"f\u200Bi"))).front(), ligatureFi);
    CHECK_EQUAL(glyphsOf(shaped(shaper, std::u16string_view(u"f\u200Ci"))).front(), letterF);
    for (std::u16string_view run : {u"f\u200Di", u"f\u200Bi", u"f\u200Ci", u"f\u200D\u200Bi"}) {
        CHECK_EQUAL(differenceWithoutOffsets(shaper, font, run), "");
    }
}

// A lookup ignoring marks ligates across the acute, which stays after the ligature; one that does not is blocked by it.
TEST(ligatureAcrossSkippedMarks) {
    const test::OpenedFont ignoring = ligatureFont({fiLigature(text::lookupFlag::ignoreMarks)});
    text::Shaper skipping = ignoring.latinShaper();
    const auto glyphs = shaped(skipping, std::u16string_view(u"f\u0301i"));
    CHECK(glyphsOf(glyphs) == (std::vector<std::uint16_t>{ligatureFi, acute}));
    CHECK(clustersOf(glyphs) == (std::vector<std::uint32_t>{0, 0}));
    CHECK_EQUAL(differenceWithoutOffsets(skipping, ignoring, u"f\u0301i"), "");
    const test::OpenedFont plain = ligatureFont({fiLigature()});
    text::Shaper blocked = plain.latinShaper();
    CHECK_EQUAL(glyphsOf(shaped(blocked, std::u16string_view(u"f\u0301i"))).front(), letterF);
    CHECK_EQUAL(differenceWithoutOffsets(blocked, plain, u"f\u0301i"), "");
    // A glyph the flag skips starts no ligature either: the acute, under a lookup ignoring marks.
    const test::OpenedFont markFirst = ligatureFont(
        {ligatures(acute, {{.glyph = ligatureOfMarks, .laterComponents = {letterA}}}, text::lookupFlag::ignoreMarks)});
    text::Shaper markStarting = markFirst.latinShaper();
    CHECK(glyphsOf(shaped(markStarting, std::u16string_view(u"A\u0301A"))) ==
          (std::vector<std::uint16_t>{letterA, acute, letterA}));
    CHECK_EQUAL(differenceWithoutOffsets(markStarting, markFirst, u"A\u0301A"), "");
}

// CGJ is passed over between letters, but blocks where it keeps marks from reordering: between an acute (230) and a
// grave below (220), not between the grave below and an acute.
TEST(ligatureAndGraphemeJoiner) {
    const test::OpenedFont letters = ligatureFont({fiLigature()});
    text::Shaper betweenLetters = letters.latinShaper();
    CHECK_EQUAL(glyphsOf(shaped(betweenLetters, std::u16string_view(u"f\u034Fi"))).front(), ligatureFi);
    CHECK_EQUAL(differenceWithoutOffsets(betweenLetters, letters, u"f\u034Fi"), "");
    const test::OpenedFont marks = ligatureFont({
        ligatures(acute, {{.glyph = ligatureOfMarks, .laterComponents = {graveBelow}}}),
        ligatures(graveBelow, {{.glyph = ligatureOfMarks, .laterComponents = {acute}}}),
    });
    text::Shaper betweenMarks = marks.latinShaper();
    CHECK(glyphsOf(shaped(betweenMarks, std::u16string_view(u"A\u0301\u034F\u0316"))).size() == 4);
    CHECK(glyphsOf(shaped(betweenMarks, std::u16string_view(u"A\u0316\u034F\u0301"))).size() == 3);
    for (std::u16string_view run : {u"A\u0301\u034F\u0316", u"A\u0316\u034F\u0301", u"\u034Fi", u"f\u034F"}) {
        CHECK_EQUAL(differenceWithoutOffsets(betweenMarks, marks, run), "");
    }
    // Two marks of one class, and a mark before a letter: nothing to reorder, so CGJ is passed over.
    const test::OpenedFont repeated = ligatureFont({
        ligatures(acute, {{.glyph = ligatureOfMarks, .laterComponents = {acute}},
                          {.glyph = ligatureFi, .laterComponents = {letterI}}}),
    });
    text::Shaper passing = repeated.latinShaper();
    CHECK(glyphsOf(shaped(passing, std::u16string_view(u"A\u0301\u034F\u0301"))).size() == 3);
    CHECK(glyphsOf(shaped(passing, std::u16string_view(u"A\u0301\u034Fi"))).size() == 3);
    for (std::u16string_view run : {u"A\u0301\u034F\u0301", u"A\u0301\u034Fi"}) {
        CHECK_EQUAL(differenceWithoutOffsets(passing, repeated, run), "");
    }
}

// A tag character, default-ignorable but hidden, blocks; here the font has no glyph for it.
TEST(ligatureBlockedByTag) {
    const test::OpenedFont font = ligatureFont({fiLigature()});
    text::Shaper shaper = font.latinShaper();
    CHECK_EQUAL(glyphsOf(shaped(shaper, std::u16string_view(u"f\U000E0041i"))).front(), letterF);
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"f\U000E0041i"), "");
}

// A ligature of one component replaces its glyph in place (Ligature::apply's special case); a ligature made from a
// fallback space has its own advance, not the space's kind's: U+2003, which the font lacks, and A.
TEST(ligatureOfOneAndOfFallbackSpace) {
    const test::OpenedFont one = ligatureFont({ligatures(letterA, {{.glyph = ligatureFi}})});
    text::Shaper inPlace = one.latinShaper();
    CHECK(glyphsOf(shaped(inPlace, std::u16string_view(u"A"))) == (std::vector<std::uint16_t>{ligatureFi}));
    CHECK_EQUAL(differenceWithoutOffsets(inPlace, one, u"A"), "");
    // Not ligated, a fallback space replaced so keeps its width by its kind, an em.
    const test::OpenedFont spaceOfOne = ligatureFont({ligatures(space, {{.glyph = ligatureSpaceA}})});
    text::Shaper spaceInPlace = spaceOfOne.latinShaper();
    const auto emSpace = shaped(spaceInPlace, std::u16string_view(u"\u2003"));
    REQUIRE(emSpace.size() == 1);
    CHECK(emSpace[0] == (text::ShapedGlyph{.glyph = ligatureSpaceA, .cluster = 0, .xAdvance = 1000}));
    CHECK_EQUAL(differenceWithoutOffsets(spaceInPlace, spaceOfOne, u"\u2003"), "");
    const test::OpenedFont spaceFont =
        ligatureFont({ligatures(space, {{.glyph = ligatureSpaceA, .laterComponents = {letterA}}})});
    text::Shaper spaces = spaceFont.latinShaper();
    const auto glyphs = shaped(spaces, std::u16string_view(u"\u2003A"));
    REQUIRE(glyphs.size() == 1);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = ligatureSpaceA, .cluster = 0, .xAdvance = 116}));
    CHECK_EQUAL(differenceWithoutOffsets(spaces, spaceFont, u"\u2003A"), "");
}

// A ligature lookup may apply only in a run holding a first component and a second (HarfBuzz's digest_second): fi
// needs both f and i; it may start at f, never at i.
TEST(ligatureLookupNeedsASecondComponent) {
    const test::OpenedFont font = ligatureFont({fiLigature()});
    const text::SubstitutionLookup lookup = test::lookupOf(font, 0);
    CHECK(lookup.mayStartAt(letterF));
    CHECK(!lookup.mayStartAt(letterI));
    CHECK(lookup.mayApplyIn(digestOf({letterF, letterI})));
    CHECK(!lookup.mayApplyIn(digestOf({letterF, letterA})));
    CHECK(!lookup.mayApplyIn(digestOf({letterI})));
}

// A ligature of one component needs no second glyph, so a run of its first alone lets the lookup through.
TEST(ligatureOfOneNeedsNoSecond) {
    const test::OpenedFont font = ligatureFont({ligatures(letterA, {{.glyph = ligatureFi}})});
    CHECK(test::lookupOf(font, 0).mayApplyIn(digestOf({letterA})));
}

// Components an earlier lookup made ligate though the run started without them: A to f before fi in a run of A i,
// A to i before fi in a run of f A.
TEST(ligatureOfGlyphsAnEarlierLookupMade) {
    const auto aTo = [](std::uint16_t glyph) {
        return test::LayoutLookup{
            .type = test::gsubType::single,
            .subtables = {test::singleSubstFormat1(test::coverageFormat1({letterA}), glyph - letterA)}};
    };
    const test::OpenedFont first = ligatureFont({aTo(letterF), fiLigature()});
    text::Shaper firstMade = first.latinShaper();
    CHECK(glyphsOf(shaped(firstMade, std::u16string_view(u"Ai"))) == (std::vector<std::uint16_t>{ligatureFi}));
    CHECK_EQUAL(differenceWithoutOffsets(firstMade, first, u"Ai"), "");
    const test::OpenedFont second = ligatureFont({aTo(letterI), fiLigature()});
    text::Shaper secondMade = second.latinShaper();
    CHECK(glyphsOf(shaped(secondMade, std::u16string_view(u"fA"))) == (std::vector<std::uint16_t>{ligatureFi}));
    CHECK_EQUAL(differenceWithoutOffsets(secondMade, second, u"fA"), "");
}

// HarfBuzz matches at most HB_MAX_CONTEXT_LENGTH components, 64: 64 f's ligate, 65 do not.
TEST(ligatureOfAtMost64Components) {
    const test::OpenedFont font = ligatureFont({
        ligatures(letterF, {{.glyph = ligatureLong, .laterComponents = std::vector<std::uint16_t>(64, letterF)},
                            {.glyph = ligatureFfi, .laterComponents = std::vector<std::uint16_t>(63, letterF)}}),
    });
    text::Shaper shaper = font.latinShaper();
    CHECK_EQUAL(glyphsOf(shaped(shaper, std::u16string(65, u'f'))).front(), ligatureFfi);
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, std::u16string(65, u'f')), "");
}

// A ligature longer than what is left of the run, or of no components, matches nothing.
TEST(ligatureNeedsItsComponents) {
    const test::OpenedFont font = ligatureFont({
        ligatures(letterF, {{.glyph = ligatureFfi, .laterComponents = {letterF, letterI}},
                            {.glyph = ligatureFf, .laterComponents = {}, .componentCount = 0}}),
    });
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"ff"))) == (std::vector<std::uint16_t>{letterF, letterF}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"ff"), "");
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
        text::Shaper shaper = font.latinShaper();
        CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"fii"))) ==
              (std::vector<std::uint16_t>{letterA, letterI, letterI}));
    }
}

namespace {

// A single substitution of the glyph to the unused ligature glyph 17, by a lookup of this flag: whether it runs shows
// whether the flag skips the glyph, so which class it has.
test::LayoutLookup probeLookup(std::uint16_t glyph, std::uint16_t flag) {
    return {.type = test::gsubType::single,
            .flag = flag,
            .subtables = {test::singleSubstFormat2(test::coverageFormat1({glyph}), {ligatureLong})}};
}

} // namespace

// Without GDEF, a ligature's class is HarfBuzz's guess (ligate_input): of letters, or of a mark and a letter, a
// ligature, which a lookup ignoring ligatures passes over and which keeps its advance; of a base glyph and marks, a
// base glyph still; of marks, a mark, zeroed.
TEST(ligatureClassesWithoutGdef) {
    const test::OpenedFont letters =
        ligatureFont({fiLigature(), probeLookup(ligatureFi, text::lookupFlag::ignoreLigatures)});
    text::Shaper fromLetters = letters.latinShaper();
    CHECK(glyphsOf(shaped(fromLetters, std::u16string_view(u"fi"))) == (std::vector<std::uint16_t>{ligatureFi}));
    CHECK_EQUAL(differenceWithoutOffsets(fromLetters, letters, u"fi"), "");
    const test::OpenedFont markAndLetter =
        ligatureFont({ligatures(acute, {{.glyph = ligatureFi, .laterComponents = {letterI}}})});
    text::Shaper fromMarkAndLetter = markAndLetter.latinShaper();
    const auto ligated = shaped(fromMarkAndLetter, std::u16string_view(u"A\u0301i"));
    REQUIRE(ligated.size() == 2);
    CHECK_EQUAL(ligated[1].xAdvance, 112);
    CHECK_EQUAL(differenceWithoutOffsets(fromMarkAndLetter, markAndLetter, u"A\u0301i"), "");
    const test::OpenedFont baseAndMark = ligatureFont({
        ligatures(letterA, {{.glyph = ligatureSpaceA, .laterComponents = {acute}}}),
        probeLookup(ligatureSpaceA, text::lookupFlag::ignoreLigatures),
    });
    text::Shaper fromBaseAndMark = baseAndMark.latinShaper();
    CHECK(glyphsOf(shaped(fromBaseAndMark, std::u16string_view(u"A\u0301"))) ==
          (std::vector<std::uint16_t>{ligatureLong}));
    CHECK_EQUAL(differenceWithoutOffsets(fromBaseAndMark, baseAndMark, u"A\u0301"), "");
    const test::OpenedFont marks =
        ligatureFont({ligatures(graveBelow, {{.glyph = ligatureOfMarks, .laterComponents = {acute}}})});
    text::Shaper fromMarks = marks.latinShaper();
    const auto markLigature = shaped(fromMarks, std::u16string_view(u"A\u0316\u0301"));
    REQUIRE(markLigature.size() == 2);
    CHECK_EQUAL(markLigature[1].xAdvance, 0);
    CHECK_EQUAL(differenceWithoutOffsets(fromMarks, marks, u"A\u0316\u0301"), "");
}

// With GDEF's classes, the ligature takes its own: fi a mark there, zeroed.
TEST(ligatureTakesGdefClass) {
    const test::OpenedFont font = test::gsubFont({
        .characters = {U'f', U'i', U'l', 0x0301, 0x0316, 0x200D, 0x200C, 0x034F, U' ', 0x200B, U'A'},
        .extraGlyphs = 6,
        .lookups = {fiLigature()},
        .gdef =
            test::gdefTable({.glyphClassDef = test::classDefFormat1(letterF, {1, 1, 1, 3, 3, 1, 1, 1, 1, 1, 1, 3})}),
    });
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"Afi"));
    REQUIRE(glyphs.size() == 2);
    CHECK_EQUAL(glyphs[1].xAdvance, 0);
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"Afi"), "");
}

// A multiple substitution of a ligature makes base glyphs (MultipleSubst's klass): f out of fi, which a lookup ignoring
// base glyphs then passes over.
TEST(multipleSubstitutionOfLigatureMakesBases) {
    const test::OpenedFont font = ligatureFont({
        fiLigature(),
        {.type = test::gsubType::multiple,
         .subtables = {test::multipleSubstFormat1(test::coverageFormat1({ligatureFi}), {{letterF, letterI}})}},
        probeLookup(letterF, text::lookupFlag::ignoreBaseGlyphs),
    });
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"fi"))) == (std::vector<std::uint16_t>{letterF, letterI}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"fi"), "");
}

// A Sequence of one glyph replaces fi in place (replace_glyph), not as a piece: it keeps its Ligature class, so a
// lookup ignoring ligatures passes over it.
TEST(multipleSubstitutionOfOneKeepsLigature) {
    const test::OpenedFont font = ligatureFont({
        fiLigature(),
        {.type = test::gsubType::multiple,
         .subtables = {test::multipleSubstFormat1(test::coverageFormat1({ligatureFi}), {{ligatureFf}})}},
        probeLookup(ligatureFf, text::lookupFlag::ignoreLigatures),
    });
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"fi"))) == (std::vector<std::uint16_t>{ligatureFf}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"fi"), "");
}

// A mark inside an earlier ligature belongs to it (match_input): A cannot take the acute fi was made around, past fi
// (ignored as a ligature), but takes an acute of its own.
TEST(ligatureNeverTakesAnotherLigaturesMark) {
    const test::OpenedFont font = ligatureFont({
        fiLigature(text::lookupFlag::ignoreMarks),
        ligatures(letterA, {{.glyph = ligatureSpaceA, .laterComponents = {acute}}}, text::lookupFlag::ignoreLigatures),
    });
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"Af\u0301i"))) ==
          (std::vector<std::uint16_t>{letterA, ligatureFi, acute}));
    CHECK_EQUAL(glyphsOf(shaped(shaper, std::u16string_view(u"A\u0301fi"))).front(), ligatureSpaceA);
    for (std::u16string_view run : {u"Af\u0301i", u"A\u0301fi"}) {
        CHECK_EQUAL(differenceWithoutOffsets(shaper, font, run), "");
    }
}

// Marks on two components of ffi ligate only when ffi is ignored by the lookup (harfbuzz issue 545); on one component
// they ligate either way. Each mark knows its component by the components before it.
TEST(ligatureOfMarksOnComponents) {
    const test::LayoutLookup ffi = ligatures(letterF, {{.glyph = ligatureFfi, .laterComponents = {letterF, letterI}}},
                                             text::lookupFlag::ignoreMarks);
    // Grave below before acute, the order HarfBuzz sorts adjacent marks into (classes 220, 230).
    const test::LayoutLookup marksJoined =
        ligatures(graveBelow, {{.glyph = ligatureOfMarks, .laterComponents = {acute}}});
    const test::OpenedFont strict = ligatureFont({ffi, marksJoined});
    text::Shaper refusing = strict.latinShaper();
    CHECK(glyphsOf(shaped(refusing, std::u16string_view(u"f\u0316f\u0301i"))) ==
          (std::vector<std::uint16_t>{ligatureFfi, graveBelow, acute}));
    CHECK(glyphsOf(shaped(refusing, std::u16string_view(u"f\u0316\u0301fi"))) ==
          (std::vector<std::uint16_t>{ligatureFfi, ligatureOfMarks}));
    const test::OpenedFont lenient = ligatureFont({
        ffi,
        ligatures(graveBelow, {{.glyph = ligatureOfMarks, .laterComponents = {acute}}},
                  text::lookupFlag::ignoreLigatures),
    });
    text::Shaper allowing = lenient.latinShaper();
    CHECK(glyphsOf(shaped(allowing, std::u16string_view(u"f\u0316f\u0301i"))) ==
          (std::vector<std::uint16_t>{ligatureFfi, ligatureOfMarks}));
    for (std::u16string_view run : {u"f\u0316f\u0301i", u"f\u0316\u0301fi", u"f\u0301f\u0316i"}) {
        CHECK_EQUAL(differenceWithoutOffsets(refusing, strict, run), "");
        CHECK_EQUAL(differenceWithoutOffsets(allowing, lenient, run), "");
    }
}

// HarfBuzz's ligature ids (_hb_allocate_lig_id): the low three bits of the run's 8-bit serial, counted up, neither ever
// 0: 1 to 7, then 1 to 7 again, the serial passing over every multiple of 8, and 0 when it wraps.
TEST(ligatureIdsCycle) {
    text::LigatureIds ids;
    std::vector<std::uint8_t> first;
    for (int count = 0; count < 16; ++count) {
        first.push_back(ids.next());
    }
    CHECK(first == (std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6, 7, 1, 2, 3, 4, 5, 6, 7, 1, 2}));
    bool anyZero = false;
    for (int count = 0; count < 1000; ++count) {
        anyZero = anyZero || ids.next() == 0;
    }
    CHECK(!anyZero);
}

// The search for the ligature a mark belongs to passes back over that ligature's other marks to the ligature itself:
// of two grave belows on ffi's first component, the second joins the acute on its second, as ffi is ignored.
TEST(ligatureOfMarksFindsTheirLigature) {
    const test::OpenedFont font = ligatureFont({
        ligatures(letterF, {{.glyph = ligatureFfi, .laterComponents = {letterF, letterI}}},
                  text::lookupFlag::ignoreMarks),
        ligatures(graveBelow, {{.glyph = ligatureOfMarks, .laterComponents = {acute}}},
                  text::lookupFlag::ignoreLigatures),
    });
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"f\u0316\u0316f\u0301i"))) ==
          (std::vector<std::uint16_t>{ligatureFfi, graveBelow, ligatureOfMarks}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"f\u0316\u0316f\u0301i"), "");
}

// A ligature whose last component is a ligature takes over the marks after it that belonged to that one: the grave
// below fi was made around belongs to ffi once f and fi join, so a lookup ignoring ffi joins it to the acute.
TEST(ligatureTakesOverMarksAfterIt) {
    const test::OpenedFont font = ligatureFont({
        fiLigature(text::lookupFlag::ignoreMarks),
        ligatures(letterF, {{.glyph = ligatureFfi, .laterComponents = {ligatureFi}}}),
        ligatures(graveBelow, {{.glyph = ligatureOfMarks, .laterComponents = {acute}}},
                  text::lookupFlag::ignoreLigatures),
    });
    text::Shaper shaper = font.latinShaper();
    CHECK(glyphsOf(shaped(shaper, std::u16string_view(u"ff\u0316i\u0301"))) ==
          (std::vector<std::uint16_t>{ligatureFfi, ligatureOfMarks}));
    CHECK_EQUAL(differenceWithoutOffsets(shaper, font, u"ff\u0316i\u0301"), "");
}
