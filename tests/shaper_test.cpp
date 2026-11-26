#include "file_names.h"
#include "font_builder.h"
#include "harfbuzz_shaper.h"
#include "opened_font.h"
#include "test.h"

#include "base/byte_view.h"
#include "platform/mapped_file.h"
#include "platform/system_fonts.h"
#include "text/font.h"
#include "text/shaper.h"
#include "text/table_directory.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The shaper: each edge case on its own, then every glyph of a set of texts matching HarfBuzz's, kerning its only
// feature, in the test fonts and in every face on this machine.

namespace {

std::vector<text::ShapedGlyph> shaped(text::Shaper& shaper, std::span<const char16_t> run) {
    std::vector<text::ShapedGlyph> glyphs;
    shaper.shape(run, glyphs);
    return glyphs;
}

const char16_t loneHigh[] = {u'A', 0xD83D, u'B'};
const char16_t loneLow[] = {u'A', 0xDE00};
const char16_t highLast[] = {0xD83D};

// Texts every font is shaped with: letters, the pairs fonts kern most, digits, punctuation, a pair of surrogates and
// lone ones; every space HarfBuzz falls back for, U+2011, default-ignorables between letters and between a kerned
// pair, those HarfBuzz draws anyway. No other letters past ASCII: HarfBuzz decomposes accented letters a font lacks,
// which comes with marks. No default-ignorable HarfBuzz merges into the cluster before (ZWJ, marks, variation
// selectors, tags): grapheme clusters come with marks.
const std::vector<std::u16string_view> comparedTexts = {
    u"a\u2000b\u2001c\u2002d\u2003e\u2004f\u2005g\u2006h\u2007i\u2008j",
    u"j\u2009k\u200Al\u202Fm\u205Fn\u3000o\u00A0p\u1680q",
    u"non\u2011breaking \u2010 hyphens",
    u"A\u200BV A\u00ADV soft\u00ADhyphen \u200E\u200F\u202A\u202E\u2060\u2066\uFEFF x\u200Cy",
    u"\uFFF0x\U0001D173y\U000E0001z \u115F\u3164\uFFA0\U0001BCA0",
    u"The quick brown fox jumps over the lazy dog.",
    u"AVAWAY To Ta Te Tr Ty Va We Yo LT LV L' F. P, r. y. AVATAR WAVE",
    u"0123456789 (1,234.56) +-=*/ $%&@# 10:45 1/2",
    u"\"Quotes\" 'single' [brackets] {braces} <angles> a_b|c~d^e`f\\g",
    u"KERNING kerning Kerning kErNiNg",
    u"A\U0001F600B\U00010000",
    {loneHigh, std::size(loneHigh)},
    {loneLow, std::size(loneLow)},
    {highLast, std::size(highLast)},
    u"",
};

// Texts of grapheme clusters, compared by clusters alone until marks' advances are zeroed (roadmap piece 2b): marks
// (Mn, Mc, Me) after letters with no precomposed form, as HarfBuzz composes the ones a font has; ZWJ sequences, an
// emoji modifier, flags paired from three regional indicators, a tag sequence, a Katakana
// sound mark; marks at the start, after a default-ignorable and after ZWJ. No variation selector: a font with a
// format 14 cmap draws its sequence as one glyph (roadmap piece 7).
const std::vector<std::u16string_view> clusterTexts = {
    u"x\u0301x\u0300\u0301q\u0336x\u20DDx\u0903",
    u"\U0001F468\u200D\U0001F469 \U0001F44D\U0001F3FD x\u200D\u00A9",
    u"\U0001F1EB\U0001F1F7\U0001F1E9 \U0001F3F4\U000E0067\U000E0062\U000E007F \uFF76\uFF9E",
    u"\u0301x \u200B\u0301x\u200Dy a\u200D\u0301b",
};

// Where our clusters first differ from HarfBuzz's, or "" when the glyph counts and every cluster match.
std::string clusterDifferenceFromHarfBuzz(text::Shaper& shaper, std::span<const std::uint8_t> fontBytes,
                                          std::uint32_t faceIndex, std::u16string_view run) {
    const auto ours = shaped(shaper, run);
    const auto theirs = test::shapeWithHarfBuzz(fontBytes, faceIndex, run);
    if (ours.size() != theirs.size()) {
        return std::format("{} glyphs, HarfBuzz {}", ours.size(), theirs.size());
    }
    for (std::size_t index = 0; index < ours.size(); ++index) {
        if (ours[index].cluster != theirs[index].cluster) {
            return std::format("glyph {}: cluster {}, HarfBuzz {}", index, ours[index].cluster, theirs[index].cluster);
        }
    }
    return "";
}

// Where our glyphs first differ from HarfBuzz's, or "" when every one matches.
std::string differenceFromHarfBuzz(text::Shaper& shaper, std::span<const std::uint8_t> fontBytes,
                                   std::uint32_t faceIndex, std::u16string_view run) {
    const auto ours = shaped(shaper, run);
    const auto theirs = test::shapeWithHarfBuzz(fontBytes, faceIndex, run);
    for (std::size_t index = 0; index < ours.size() && index < theirs.size(); ++index) {
        const test::HarfBuzzGlyph mine = {
            .glyph = ours[index].glyph,
            .cluster = ours[index].cluster,
            .xAdvance = ours[index].xAdvance,
            .xOffset = ours[index].xOffset,
            .yOffset = ours[index].yOffset,
        };
        if (mine != theirs[index]) {
            return std::format("glyph {}: ours {}, HarfBuzz {}", index, test::describe(mine),
                               test::describe(theirs[index]));
        }
    }
    if (ours.size() != theirs.size()) {
        return std::format("{} glyphs, HarfBuzz {}", ours.size(), theirs.size());
    }
    return "";
}

// Every compared text in the font: the first difference, or "".
std::string differenceInFont(std::span<const std::uint8_t> fontBytes, std::uint32_t faceIndex, text::Shaper& shaper) {
    for (std::size_t index = 0; index < comparedTexts.size(); ++index) {
        const std::string difference = differenceFromHarfBuzz(shaper, fontBytes, faceIndex, comparedTexts[index]);
        if (!difference.empty()) {
            return std::format("text {}: {}", index, difference);
        }
    }
    return "";
}

// Every cluster text in the font: the first difference, or "".
std::string clusterDifferenceInFont(std::span<const std::uint8_t> fontBytes, std::uint32_t faceIndex,
                                    text::Shaper& shaper) {
    for (std::size_t index = 0; index < clusterTexts.size(); ++index) {
        const std::string difference = clusterDifferenceFromHarfBuzz(shaper, fontBytes, faceIndex, clusterTexts[index]);
        if (!difference.empty()) {
            return std::format("cluster text {}: {}", index, difference);
        }
    }
    return "";
}

// Faces known to differ from HarfBuzz, each until the roadmap piece that closes the gap. Ebrima's GDEF makes its
// grave accent a mark, whose advance HarfBuzz zeroes: piece 2.
const std::vector<std::string_view> knownDifferent = {"ebrima.ttf", "ebrimabd.ttf"};

} // namespace

TEST(shaperEmptyRunHasNoGlyphs) {
    const test::OpenedFont ahem(test::ahem);
    text::Shaper shaper = ahem.latinShaper();
    std::vector<text::ShapedGlyph> glyphs = {{.glyph = 5}};
    shaper.shape(std::u16string_view(), glyphs);
    CHECK(glyphs.empty());
}

// One glyph a character, its cluster where it starts, its advance hmtx's (Ahem's are all 1000), the list replaced.
TEST(shaperMapsCharactersToGlyphs) {
    const test::OpenedFont ahem(test::ahem);
    text::Shaper shaper = ahem.latinShaper();
    std::vector<text::ShapedGlyph> glyphs;
    shaper.shape(std::u16string_view(u"xyz"), glyphs);
    shaper.shape(std::u16string_view(u"AB"), glyphs);
    CHECK_EQUAL(glyphs.size(), 2u);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = ahem.glyph(U'A'), .cluster = 0, .xAdvance = 1000}));
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = ahem.glyph(U'B'), .cluster = 1, .xAdvance = 1000}));
}

// A character past the BMP is one glyph whose cluster counts both code units; one Ahem lacks is .notdef.
TEST(shaperReadsSurrogatePairs) {
    const test::OpenedFont ahem(test::ahem);
    text::Shaper shaper = ahem.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"A\U0001F600B"));
    CHECK_EQUAL(glyphs.size(), 3u);
    CHECK_EQUAL(glyphs[1].glyph, 0);
    CHECK_EQUAL(glyphs[1].cluster, 1u);
    CHECK_EQUAL(glyphs[1].xAdvance, ahem.glyphs.metrics(0).advanceWidth);
    CHECK_EQUAL(glyphs[2].cluster, 3u);
}

// A surrogate alone, high or low, last or not, is U+FFFD, which DejaVu Sans draws.
TEST(shaperReplacesLoneSurrogates) {
    const test::OpenedFont dejaVu(test::dejaVuSans);
    const std::uint16_t replacement = dejaVu.glyph(0xFFFD);
    REQUIRE(replacement != 0);
    text::Shaper shaper = dejaVu.latinShaper();
    const auto high = shaped(shaper, loneHigh);
    CHECK_EQUAL(high.size(), 3u);
    CHECK_EQUAL(high[1].glyph, replacement);
    CHECK_EQUAL(high[2].cluster, 2u);
    CHECK_EQUAL(shaped(shaper, loneLow)[1].glyph, replacement);
    CHECK_EQUAL(shaped(shaper, highLast)[0].glyph, replacement);
}

// Ahem lacks U+2000 but has U+2002, its canonical decomposition; it lacks U+205F, drawn as its space at 4/18 em.
TEST(shaperFallsBackForSpaces) {
    const test::OpenedFont ahem(test::ahem);
    REQUIRE(ahem.glyph(0x2000) == 0 && ahem.glyph(0x205F) == 0);
    text::Shaper shaper = ahem.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"\u2000\u205F"));
    REQUIRE(glyphs.size() == 2);
    CHECK_EQUAL(glyphs[0].glyph, ahem.glyph(0x2002));
    CHECK_EQUAL(glyphs[1].glyph, ahem.glyph(U' '));
    CHECK_EQUAL(glyphs[1].xAdvance, 1000 * 4 / 18);
}

// Default-ignorables HarfBuzz merges into the cluster before, which the compared texts leave out (ZWJ, CGJ, a
// variation selector), are hidden all the same: the space glyph, no advance.
TEST(shaperHidesJoinersAndMarks) {
    const test::OpenedFont dejaVu(test::dejaVuSans);
    text::Shaper shaper = dejaVu.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"a\u200Db\u034Fc\uFE0F"));
    REQUIRE(glyphs.size() == 6);
    for (std::size_t index : {1u, 3u, 5u}) {
        CHECK_EQUAL(glyphs[index].glyph, dejaVu.glyph(U' '));
        CHECK_EQUAL(glyphs[index].xAdvance, 0);
    }
}

// A font with no space glyph: default-ignorables are left out, the ones leading giving their cluster to the first
// glyph, and a space it lacks stays .notdef. Glyph 1 is A.
TEST(shaperWithoutSpaceGlyph) {
    const std::vector<std::uint8_t> square = test::simpleGlyph({{{0, 0}, {200, 0}, {200, 200}, {0, 200}}});
    auto tables = test::fontWithGlyphs({{}, square});
    tables = test::withTable(tables, test::cmapTable({{.subtable = test::format4Subtable({
                                                           {.startCode = 0x41, .endCode = 0x41, .idDelta = 1 - 0x41},
                                                           {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                                       })}}));
    const test::OpenedFont font(test::fontFile(tables));
    text::Shaper shaper = font.latinShaper();
    const std::u16string_view text = u"\u200B\u200BA\u200BA\u2003A";
    const auto glyphs = shaped(shaper, text);
    REQUIRE(glyphs.size() == 4);
    CHECK_EQUAL(glyphs[0].cluster, 0u);
    CHECK_EQUAL(glyphs[1].cluster, 4u);
    CHECK_EQUAL(glyphs[2].glyph, 0);
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, text), "");
    // A grapheme cluster after the leading one left out takes its cluster whole, the mark (.notdef here) too.
    const std::u16string_view merged = u"\u200BA\u0301A";
    const auto mergedGlyphs = shaped(shaper, merged);
    REQUIRE(mergedGlyphs.size() == 3);
    CHECK_EQUAL(mergedGlyphs[1].cluster, 0u);
    CHECK_EQUAL(mergedGlyphs[2].cluster, 3u);
    CHECK_EQUAL(clusterDifferenceFromHarfBuzz(shaper, font.bytes, 0, merged), "");
}

// A pair whose first glyph is a default-ignorable's, moving it right: hidden, it keeps no x offset, as HarfBuzz.
// U+200B is glyph 1, B glyph 2, the space glyph 3.
TEST(shaperHiddenGlyphKeepsNoOffset) {
    auto tables = test::fontWithGlyphs({{}, {}, {}, {}});
    tables =
        test::withTable(tables, test::cmapTable({{.subtable = test::format4Subtable({
                                                      {.startCode = 0x20, .endCode = 0x20, .idDelta = 3 - 0x20},
                                                      {.startCode = 0x42, .endCode = 0x42, .idDelta = 2 - 0x42},
                                                      {.startCode = 0x200B, .endCode = 0x200B, .idDelta = 1 - 0x200B},
                                                      {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                                  })}}));
    // Value format 0x0001: x placement.
    const std::vector<std::uint8_t> pairs = test::pairPosFormat1(0x0001, 0, test::coverageFormat1({1}),
                                                                 {{{.secondGlyph = 2, .first = {.xPlacement = 50}}}});
    tables = test::withTable(tables,
                             test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}},
                                               {{.tag = "kern", .lookups = {0}}}, {{.type = 2, .subtables = {pairs}}}));
    const test::OpenedFont font(test::fontFile(tables));
    text::Shaper shaper = font.latinShaper();
    const std::u16string_view text = u"\u200BB";
    const auto glyphs = shaped(shaper, text);
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = 3, .cluster = 0, .xAdvance = 0}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, text), "");
}

// A mark joins the cluster of the letter before; the letter after starts its own.
TEST(shaperMergesGraphemeClusters) {
    const test::OpenedFont dejaVu(test::dejaVuSans);
    text::Shaper shaper = dejaVu.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"x\u0301\u0323y"));
    REQUIRE(glyphs.size() == 4);
    CHECK_EQUAL(glyphs[1].cluster, 0u);
    CHECK_EQUAL(glyphs[2].cluster, 0u);
    CHECK_EQUAL(glyphs[3].cluster, 3u);
}

// DejaVu Sans kerns A against V by GPOS: A's advance shortened.
TEST(shaperKernsByGpos) {
    const test::OpenedFont dejaVu(test::dejaVuSans);
    text::Shaper shaper = dejaVu.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"AV"));
    CHECK(glyphs[0].xAdvance < dejaVu.glyphs.metrics(glyphs[0].glyph).advanceWidth);
}

// Without its GPOS, DejaVu Sans kerns by its kern table, which moves the second glyph too (HarfBuzz's split): an x
// offset, not only advances.
TEST(shaperKernsByKernTable) {
    const auto bytes =
        test::fontFile(test::withoutTable(test::tablesOf(test::readFontBytes(test::dejaVuSans)), "GPOS"));
    const test::OpenedFont dejaVu(bytes);
    text::Shaper shaper = dejaVu.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"AV"));
    CHECK(glyphs[1].xOffset != 0);
    CHECK_EQUAL(differenceInFont(dejaVu.bytes, 0, shaper), "");
}

// A pair kerning that moves its first glyph right and up: the placements become its offsets, as HarfBuzz's. A font
// of three empty glyphs (advances 100, 101, 102), A and B mapped to glyphs 1 and 2.
TEST(shaperPlacementsBecomeOffsets) {
    auto tables = test::fontWithGlyphs({{}, {}, {}});
    tables = test::withTable(tables, test::cmapTable({{.subtable = test::format4Subtable({
                                                           {.startCode = 0x41, .endCode = 0x42, .idDelta = 1 - 0x41},
                                                           {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                                       })}}));
    // Value format 0x0007: x placement, y placement, x advance.
    const std::vector<std::uint8_t> pairs =
        test::pairPosFormat1(0x0007, 0, test::coverageFormat1({1}),
                             {{{.secondGlyph = 2, .first = {.xPlacement = 5, .yPlacement = 30, .xAdvance = -10}}}});
    tables = test::withTable(tables,
                             test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}},
                                               {{.tag = "kern", .lookups = {0}}}, {{.type = 2, .subtables = {pairs}}}));
    const test::OpenedFont font(test::fontFile(tables));
    text::Shaper shaper = font.latinShaper();
    const auto glyphs = shaped(shaper, std::u16string_view(u"AB"));
    REQUIRE(glyphs.size() == 2);
    CHECK(glyphs[0] == (text::ShapedGlyph{.glyph = 1, .cluster = 0, .xAdvance = 91, .xOffset = 5, .yOffset = 30}));
    CHECK(glyphs[1] == (text::ShapedGlyph{.glyph = 2, .cluster = 1, .xAdvance = 102}));
    CHECK_EQUAL(differenceFromHarfBuzz(shaper, font.bytes, 0, u"AB"), "");
}

// A font without a cmap is refused, not shaped to .notdef.
TEST(shaperRefusesFontWithoutCmap) {
    const auto bytes = test::fontFile(test::minimalFont());
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    CHECK(!text::Shaper::read(*font, text::tagOf("latn")).has_value());
}

TEST(shaperMatchesHarfBuzzInTestFonts) {
    for (const test::TestFont* testFont : {&test::ahem, &test::dejaVuSans}) {
        const test::OpenedFont opened(*testFont);
        text::Shaper shaper = opened.latinShaper();
        CHECK_EQUAL(differenceInFont(opened.bytes, 0, shaper), "");
        CHECK_EQUAL(clusterDifferenceInFont(opened.bytes, 0, shaper), "");
    }
}

// Every face on this machine that we read: none differs but those known to, and each known one still does, so the
// list shrinks as the gaps close. Faces Shaper::read refuses (CFF outlines) are skipped.
TEST(shaperMatchesHarfBuzzInSystemFaces) {
    std::size_t compared = 0;
    std::vector<std::string> unexpected;
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        const auto file = platform::MappedFile::open(face.path);
        REQUIRE(file.has_value());
        const auto font = text::openFont(base::ByteView(file->bytes()), face.faceIndex);
        REQUIRE(font.has_value());
        auto shaper = text::Shaper::read(*font, text::tagOf("latn"));
        if (!shaper) {
            continue;
        }
        ++compared;
        const std::string name = test::lowercaseFileName(face.path);
        const bool known = std::ranges::find(knownDifferent, name) != knownDifferent.end();
        const std::string difference = differenceInFont(file->bytes(), face.faceIndex, *shaper);
        if (difference.empty() && known) {
            unexpected.push_back(std::format("{} face {} matches now: off the known list", name, face.faceIndex));
        } else if (!difference.empty() && !known) {
            unexpected.push_back(std::format("{} face {}: {}", name, face.faceIndex, difference));
        }
        const std::string clusterDifference = clusterDifferenceInFont(file->bytes(), face.faceIndex, *shaper);
        if (!clusterDifference.empty()) {
            unexpected.push_back(std::format("{} face {}: {}", name, face.faceIndex, clusterDifference));
        }
    }
    CHECK(compared > 0);
    CHECK_EQUAL(unexpected.size(), 0u);
    for (std::size_t index = 0; index < unexpected.size() && index < 10; ++index) {
        CHECK_EQUAL(unexpected[index], "");
    }
}
