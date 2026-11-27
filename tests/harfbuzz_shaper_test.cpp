#include "harfbuzz_shaper.h"
#include "opened_font.h"
#include "test.h"

#include "text/kerning.h"
#include "text/table_directory.h"

#include <array>
#include <cstdint>

// The oracle itself: HarfBuzz reads our test fonts as we do, clusters count UTF-16 code units, and kerningOnly leaves
// kerning as the one feature on.

TEST(harfBuzzGivesAhemsAdvances) {
    const test::OpenedFont ahem(test::ahem);
    const auto glyphs = test::shapeWithHarfBuzz(ahem.bytes, 0, u"AB");
    CHECK_EQUAL(glyphs.size(), 2u);
    CHECK(glyphs[0] == (test::HarfBuzzGlyph{.glyph = ahem.glyph(U'A'), .cluster = 0, .xAdvance = 1000}));
    CHECK(glyphs[1] == (test::HarfBuzzGlyph{.glyph = ahem.glyph(U'B'), .cluster = 1, .xAdvance = 1000}));
}

// A character past the BMP is two code units and one glyph; Ahem has none for it, so .notdef.
TEST(harfBuzzCountsClustersInCodeUnits) {
    const test::OpenedFont ahem(test::ahem);
    const auto glyphs = test::shapeWithHarfBuzz(ahem.bytes, 0, u"A\U0001F600B");
    CHECK_EQUAL(glyphs.size(), 3u);
    CHECK_EQUAL(glyphs[1].glyph, 0);
    CHECK_EQUAL(glyphs[1].cluster, 1u);
    CHECK_EQUAL(glyphs[2].cluster, 3u);
}

// DejaVu Sans kerns A against V: HarfBuzz's advance is hmtx's plus what our own kerning adds.
TEST(harfBuzzKernsAsOurKerning) {
    const test::OpenedFont dejaVu(test::dejaVuSans);
    const std::array<text::ShapingGlyph, 2> pair = {{{.glyph = dejaVu.glyph(U'A')}, {.glyph = dejaVu.glyph(U'V')}}};
    std::array<text::ValueRecord, 2> adjustments{};
    text::Kerning::read(dejaVu.font, text::tagOf("latn"), 0).apply(pair, adjustments);
    CHECK(adjustments[0].xAdvance != 0);

    const auto glyphs = test::shapeWithHarfBuzz(dejaVu.bytes, 0, u"AV");
    CHECK_EQUAL(glyphs.size(), 2u);
    CHECK_EQUAL(glyphs[0].xAdvance, dejaVu.glyphs.metrics(pair[0].glyph).advanceWidth + adjustments[0].xAdvance);
    CHECK_EQUAL(glyphs[1].xAdvance, dejaVu.glyphs.metrics(pair[1].glyph).advanceWidth + adjustments[1].xAdvance);
}

// DejaVu Sans makes fi one glyph by liga, which HarfBuzz's defaults run and kerningOnly turns off.
TEST(harfBuzzKerningOnlyMakesNoLigature) {
    const test::OpenedFont dejaVu(test::dejaVuSans);
    CHECK_EQUAL(test::shapeWithHarfBuzz(dejaVu.bytes, 0, u"fi", "").size(), 1u);
    CHECK_EQUAL(test::shapeWithHarfBuzz(dejaVu.bytes, 0, u"fi", test::kerningOnly).size(), 2u);
}
