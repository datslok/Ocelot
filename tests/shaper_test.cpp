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
#include <utility>
#include <vector>

// The shaper: each edge case on its own, then every glyph of a set of texts matching HarfBuzz's, kerning its only
// feature, in the test fonts and in every face on this machine.

namespace {

text::Shaper latinShaper(const text::Font& font) {
    auto shaper = text::Shaper::read(font, text::tagOf("latn"));
    REQUIRE(shaper.has_value());
    return std::move(*shaper);
}

std::vector<text::ShapedGlyph> shaped(text::Shaper& shaper, std::span<const char16_t> run) {
    std::vector<text::ShapedGlyph> glyphs;
    shaper.shape(run, glyphs);
    return glyphs;
}

const char16_t loneHigh[] = {u'A', 0xD83D, u'B'};
const char16_t loneLow[] = {u'A', 0xDE00};
const char16_t highLast[] = {0xD83D};

// Texts every font is shaped with: letters, the pairs fonts kern most, digits, punctuation, a pair of surrogates and
// lone ones. Only ASCII besides: HarfBuzz decomposes accented letters a font lacks, which comes with marks.
const std::vector<std::u16string_view> comparedTexts = {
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

// Faces known to differ from HarfBuzz, each until the roadmap piece that closes the gap. Ebrima's GDEF makes its
// grave accent a mark, whose advance HarfBuzz zeroes: piece 2.
const std::vector<std::string_view> knownDifferent = {"ebrima.ttf", "ebrimabd.ttf"};

} // namespace

TEST(shaperEmptyRunHasNoGlyphs) {
    const test::OpenedFont ahem(test::ahem);
    text::Shaper shaper = latinShaper(ahem.font);
    std::vector<text::ShapedGlyph> glyphs = {{.glyph = 5}};
    shaper.shape(std::u16string_view(), glyphs);
    CHECK(glyphs.empty());
}

// One glyph a character, its cluster where it starts, its advance hmtx's (Ahem's are all 1000), the list replaced.
TEST(shaperMapsCharactersToGlyphs) {
    const test::OpenedFont ahem(test::ahem);
    text::Shaper shaper = latinShaper(ahem.font);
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
    text::Shaper shaper = latinShaper(ahem.font);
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
    text::Shaper shaper = latinShaper(dejaVu.font);
    const auto high = shaped(shaper, loneHigh);
    CHECK_EQUAL(high.size(), 3u);
    CHECK_EQUAL(high[1].glyph, replacement);
    CHECK_EQUAL(high[2].cluster, 2u);
    CHECK_EQUAL(shaped(shaper, loneLow)[1].glyph, replacement);
    CHECK_EQUAL(shaped(shaper, highLast)[0].glyph, replacement);
}

// DejaVu Sans kerns A against V by GPOS: A's advance shortened.
TEST(shaperKernsByGpos) {
    const test::OpenedFont dejaVu(test::dejaVuSans);
    text::Shaper shaper = latinShaper(dejaVu.font);
    const auto glyphs = shaped(shaper, std::u16string_view(u"AV"));
    CHECK(glyphs[0].xAdvance < dejaVu.glyphs.metrics(glyphs[0].glyph).advanceWidth);
}

// Without its GPOS, DejaVu Sans kerns by its kern table, which moves the second glyph too (HarfBuzz's split): an x
// offset, not only advances.
TEST(shaperKernsByKernTable) {
    const auto bytes =
        test::fontFile(test::withoutTable(test::tablesOf(test::readFontBytes(test::dejaVuSans)), "GPOS"));
    const test::OpenedFont dejaVu(bytes);
    text::Shaper shaper = latinShaper(dejaVu.font);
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
    text::Shaper shaper = latinShaper(font.font);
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
        text::Shaper shaper = latinShaper(opened.font);
        CHECK_EQUAL(differenceInFont(opened.bytes, 0, shaper), "");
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
    }
    CHECK(compared > 0);
    CHECK_EQUAL(unexpected.size(), 0u);
    for (std::size_t index = 0; index < unexpected.size() && index < 10; ++index) {
        CHECK_EQUAL(unexpected[index], "");
    }
}
