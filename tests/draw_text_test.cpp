#include "opened_font.h"
#include "reference_picture.h"
#include "test.h"

#include "base/pixel_buffer.h"
#include "text/draw_text.h"
#include "text/glyph_cache.h"
#include "text/line_metrics.h"
#include "text/mask_gamma.h"
#include "text/paragraph.h"
#include "text/shaper.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Filled paragraphs drawn. On Ahem at 10 px a letter is a 10 px square from 8 px above the baseline to 2 below, and
// a line 10 px high (8 + 2), so every pixel's colour is known.

namespace {

const base::Pixel black = base::rgb(0, 0, 0);
const base::Pixel white = base::rgb(255, 255, 255);

// A font's paragraph filled and drawn, white on black.
class DrawnParagraph {
public:
    DrawnParagraph(const test::TestFont& testFont, std::u16string text, float width, float pixelSize)
        : font(testFont), shaper(font.latinShaper()), paragraph(std::move(text), shaper, font.unitsPerEm()),
          cache(1 << 20), gamma(0, 1), size(pixelSize) {
        paragraph.fill(width, pixelSize, lines);
    }

    base::PixelBuffer draw(std::int32_t width, std::int32_t height, std::int32_t left, std::int32_t top) {
        base::PixelBuffer picture(width, height);
        picture.fill(picture.bounds(), black);
        const text::DrawnFace face = {.id = 0,
                                      .glyphs = font.glyphs,
                                      .unitsPerEm = font.unitsPerEm(),
                                      .lineMetrics = text::fontLineMetrics(font.font)};
        text::drawParagraph(picture, paragraph, lines, face, {.pixelSize = size, .color = white}, left, top, cache,
                            gamma);
        return picture;
    }

    const std::vector<text::ParagraphLine>& filledLines() const {
        return lines;
    }

    const text::GlyphCacheCounters& counters() const {
        return cache.counters();
    }

private:
    test::OpenedFont font;
    text::Shaper shaper;
    text::Paragraph paragraph;
    std::vector<text::ParagraphLine> lines;
    text::GlyphCache cache;
    text::MaskGamma gamma;
    float size;
};

// Whether every pixel of the box is the colour.
bool filledWith(const base::PixelBuffer& picture, base::Rect box, base::Pixel color) {
    for (std::int32_t y = box.y; y < box.y + box.height; ++y) {
        for (std::int32_t x = box.x; x < box.x + box.width; ++x) {
            if (picture.pixel(x, y) != color) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

// "AA " and "BB" from (5, 3): each line's letters in their squares, the second line 10 px below, the space blank.
TEST(drawParagraphPlacesLines) {
    DrawnParagraph paragraph(test::ahem, u"AA BB", 30, 10);
    const base::PixelBuffer picture = paragraph.draw(40, 30, 5, 3);
    CHECK(filledWith(picture, {.x = 5, .y = 3, .width = 20, .height = 10}, white));
    CHECK(filledWith(picture, {.x = 5, .y = 13, .width = 20, .height = 10}, white));
    CHECK(filledWith(picture, {.x = 25, .y = 0, .width = 15, .height = 30}, black));
    CHECK(filledWith(picture, {.x = 0, .y = 0, .width = 5, .height = 30}, black));
    CHECK(filledWith(picture, {.x = 0, .y = 0, .width = 40, .height = 3}, black));
    CHECK(filledWith(picture, {.x = 0, .y = 23, .width = 40, .height = 7}, black));
}

// The newline hangs: Ahem has no glyph for it, and its .notdef box is not drawn.
TEST(drawParagraphLeavesHangingGlyphs) {
    DrawnParagraph paragraph(test::ahem, u"AA\nBB", 100, 10);
    const base::PixelBuffer picture = paragraph.draw(40, 30, 5, 3);
    CHECK(filledWith(picture, {.x = 5, .y = 3, .width = 20, .height = 10}, white));
    CHECK(filledWith(picture, {.x = 25, .y = 0, .width = 15, .height = 30}, black));
}

// Four lines from 10 px above the buffer, which is two lines high: only the middle two are drawn, four glyphs asked
// of the cache.
TEST(drawParagraphOnlyLinesSeen) {
    DrawnParagraph paragraph(test::ahem, u"AA BB CC DD", 30, 10);
    REQUIRE(paragraph.filledLines().size() == 4u);
    const base::PixelBuffer picture = paragraph.draw(40, 20, 0, -10);
    CHECK(filledWith(picture, {.x = 0, .y = 0, .width = 20, .height = 20}, white));
    CHECK_EQUAL(paragraph.counters().hits + paragraph.counters().misses, 4u);
}

// A paragraph in DejaVu Sans, the same font file on every machine, wrapped at 300 px at 16 px, light on dark: changes
// only when shaping, line breaking, filling, line metrics or the rasterizer do.
TEST(referenceTextParagraph) {
    DrawnParagraph paragraph(
        test::dejaVuSans,
        u"Ocelot is a web browser written from scratch in C++23: its own HTML, CSS, layout, " u"painting, networking " u"and JavaScript engine. " u"Fast and capable, with " u"a built-in " u"ad" u" " u"blocker and " u"plugins written " u"in JavaScript.",
        300, 16);
    CHECK_EQUAL(paragraph.filledLines().size(), 6u);
    CHECK_REFERENCE(paragraph.draw(316, 6 * 19 + 16, 8, 8), "paragraph");
}

// At 12.5 px an Ahem square ends halfway through its 13th column: masks are drawn at the size asked, not a whole one.
TEST(drawGlyphRunFractionalSize) {
    const test::OpenedFont ahem(test::ahem);
    text::Shaper shaper = ahem.latinShaper();
    std::vector<text::ShapedGlyph> glyphs;
    shaper.shape(std::u16string_view(u"A"), glyphs);
    text::GlyphCache cache(1 << 20);
    const text::MaskGamma gamma(0, 1);
    base::PixelBuffer picture(20, 20);
    picture.fill(picture.bounds(), black);
    const text::DrawnFace face = {.id = 0, .glyphs = ahem.glyphs, .unitsPerEm = ahem.unitsPerEm()};
    text::drawGlyphRun(picture, glyphs, face, {.pixelSize = 12.5f, .color = white}, 0, 15, cache, gamma);
    CHECK(filledWith(picture, {.x = 0, .y = 14, .width = 12, .height = 1}, white));
    const base::Pixel edge = picture.pixel(12, 14);
    CHECK(edge != white && edge != black);
    CHECK(filledWith(picture, {.x = 13, .y = 0, .width = 7, .height = 20}, black));
}
