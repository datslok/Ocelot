#include "font_builder.h"
#include "image_compare.h"
#include "opened_font.h"
#include "test.h"
#include "text_line.h"

#include "base/pixel_buffer.h"
#include "text/draw_glyph.h"
#include "text/glyph_cache.h"
#include "text/mask_gamma.h"
#include "text/shaper.h"

#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

// The tests' text lines are drawn shaped: each glyph where the shaper puts it, kerning and offsets included, checked
// against the same glyphs placed by hand from the shaper's output.

namespace {

constexpr std::uint32_t pixels = 24;
constexpr std::int32_t left = 8;
constexpr std::int32_t baseline = 30;
const base::Pixel white = base::rgb(255, 255, 255);

base::PixelBuffer blankPicture() {
    base::PixelBuffer picture(100, 40);
    picture.fill(picture.bounds(), 0);
    return picture;
}

base::PixelBuffer drawnByLine(const test::OpenedFont& font, std::u16string_view text) {
    text::GlyphCache cache(1 << 20);
    const text::MaskGamma gamma(0, 1);
    text::Shaper shaper = font.latinShaper();
    base::PixelBuffer picture = blankPicture();
    test::drawTextLine(picture, font, shaper, 0, text, {.pixelSize = static_cast<float>(pixels), .color = white}, left,
                       baseline, cache, gamma);
    return picture;
}

// Each shaped glyph drawn at its pen position plus offset, in quarter pixels.
base::PixelBuffer drawnByHand(const test::OpenedFont& font, std::u16string_view text) {
    text::GlyphCache cache(1 << 20);
    const text::MaskGamma gamma(0, 1);
    text::Shaper shaper = font.latinShaper();
    std::vector<text::ShapedGlyph> glyphs;
    shaper.shape(text, glyphs);
    const double quartersPerUnit = 4.0 * pixels / font.unitsPerEm();
    base::PixelBuffer picture = blankPicture();
    std::int64_t pen = 0;
    for (const text::ShapedGlyph& glyph : glyphs) {
        const auto quarters = std::int64_t{left} * 4 + std::llround((pen + glyph.xOffset) * quartersPerUnit);
        const text::GlyphKey key = {.face = 0,
                                    .size = pixels * text::sizeUnitsPerPixel,
                                    .glyph = glyph.glyph,
                                    .phase = static_cast<std::uint8_t>(quarters & 3)};
        const text::GlyphMask& mask = cache.mask(key, font.glyphs, font.unitsPerEm());
        const auto y = baseline - static_cast<std::int32_t>(std::llround(glyph.yOffset * quartersPerUnit / 4));
        text::drawGlyphMask(picture, mask, static_cast<std::int32_t>(quarters >> 2), y, white, gamma.tableFor(white));
        pen += glyph.xAdvance;
    }
    return picture;
}

bool samePictures(const base::PixelBuffer& first, const base::PixelBuffer& second) {
    const test::ImageComparison comparison =
        test::compareImages(first, second, {.maxStepDifference = 0, .maxDifferingShare = 0});
    return comparison.sameSize && comparison.differingPixels == 0;
}

} // namespace

// DejaVu Sans kerns A against V by GPOS, shortening A's advance: V is drawn closer than A's own advance puts it.
TEST(textLineKernsByGpos) {
    const test::OpenedFont dejaVu(test::dejaVuSans);
    CHECK(samePictures(drawnByLine(dejaVu, u"AVATAR To"), drawnByHand(dejaVu, u"AVATAR To")));
}

// Without its GPOS, DejaVu Sans kerns by its kern table, which also moves the second glyph by an x offset.
TEST(textLineKernsByKernTable) {
    const auto bytes =
        test::fontFile(test::withoutTable(test::tablesOf(test::readFontBytes(test::dejaVuSans)), "GPOS"));
    const test::OpenedFont dejaVu(bytes);
    CHECK(samePictures(drawnByLine(dejaVu, u"AVATAR To"), drawnByHand(dejaVu, u"AVATAR To")));
}

// A pair kerning that moves its first glyph right and up, which no test font does: A raised and moved by its offsets.
// Three glyphs, the last two squares, mapped from A and B.
TEST(textLinePlacesByOffsets) {
    const std::vector<std::uint8_t> square = test::simpleGlyph({{{0, 0}, {200, 0}, {200, 200}, {0, 200}}});
    auto tables = test::fontWithGlyphs({{}, square, square});
    tables = test::withTable(tables, test::cmapTable({{.subtable = test::format4Subtable({
                                                           {.startCode = 0x41, .endCode = 0x42, .idDelta = 1 - 0x41},
                                                           {.startCode = 0xFFFF, .endCode = 0xFFFF, .idDelta = 1},
                                                       })}}));
    // Value format 0x0003: x placement, y placement.
    const std::vector<std::uint8_t> pairs = test::pairPosFormat1(
        0x0003, 0, test::coverageFormat1({1}), {{{.secondGlyph = 2, .first = {.xPlacement = 50, .yPlacement = 300}}}});
    tables = test::withTable(tables,
                             test::layoutTable({{.tag = "latn", .defaultFeatures = {{0}}}},
                                               {{.tag = "kern", .lookups = {0}}}, {{.type = 2, .subtables = {pairs}}}));
    const test::OpenedFont font(test::fontFile(tables));
    CHECK(samePictures(drawnByLine(font, u"AB"), drawnByHand(font, u"AB")));
}
