#include "test.h"

#include "laid_out_page.h"

#include "base/pixel_buffer.h"
#include "base/rect.h"
#include "paint/display_list.h"
#include "paint/raster.h"
#include "text/glyph_cache.h"
#include "text/mask_gamma.h"

#include <string_view>
#include <vector>

// The CPU raster (docs/research/FIRST_LAYOUT.md): a damaged rect cleared to the canvas and its runs drawn, nothing
// outside it touched. Pages in Ahem, every glyph a 1 em square: "X" at 16 px in p sits at columns 8 to 23 and, on its
// baseline at row 29, from row 16.2 to 32.2: rows 17 to 31 wholly black, 16 and 32 partly.

namespace {

constexpr base::Pixel white = base::rgb(255, 255, 255);
constexpr base::Pixel black = base::rgb(0, 0, 0);
constexpr base::Pixel red = base::rgb(255, 0, 0);

// A page recorded, with what drawing its glyphs takes, painted into a buffer filled red beforehand so untouched
// pixels show.
class PaintedPage {
public:
    explicit PaintedPage(std::u16string_view markup, int width = 100, int height = 80)
        : page(markup), list(paint::recordDisplayList(page.viewport)), buffer(width, height) {
        buffer.fill(buffer.bounds(), red);
        buffer.takeDamage();
    }

    void paint(base::Rect damage, paint::PageOrigin origin = {}) {
        paint::rasterize(list, origin, damage, buffer, {.fonts = page.fonts, .cache = cache, .gamma = gamma});
    }

    void paintAll() {
        paint(buffer.bounds());
    }

    test::LaidOutPage page;
    paint::DisplayList list;
    text::GlyphCache cache{1 << 20};
    text::MaskGamma gamma{1, 0};
    base::PixelBuffer buffer;
};

std::vector<base::Pixel> pixelsOf(const base::PixelBuffer& buffer) {
    std::vector<base::Pixel> pixels;
    for (int y = 0; y < buffer.height(); ++y) {
        const auto row = buffer.row(y);
        pixels.insert(pixels.end(), row.begin(), row.end());
    }
    return pixels;
}

} // namespace

// The whole buffer: the canvas, white for a page that declares no scheme, and the glyph's square in CanvasText.
TEST(rasterPaintsTextOnTheCanvas) {
    PaintedPage painted(u"<p>X</p>");
    painted.paintAll();
    const base::PixelBuffer& buffer = painted.buffer;
    CHECK_EQUAL(buffer.pixel(8, 17), black);
    CHECK_EQUAL(buffer.pixel(23, 31), black);
    CHECK_EQUAL(buffer.pixel(7, 20), white);
    CHECK_EQUAL(buffer.pixel(24, 20), white);
    CHECK_EQUAL(buffer.pixel(8, 15), white);
    CHECK_EQUAL(buffer.pixel(8, 33), white);
    CHECK(buffer.pixel(8, 16) != white && buffer.pixel(8, 16) != black);
    CHECK_EQUAL(buffer.pixel(99, 79), white);
}

// Only the damaged rect changes, cleared and drawn, its pixels the only damage; a rect off the buffer changes none.
TEST(rasterChangesOnlyTheDamage) {
    PaintedPage painted(u"<p>X</p>");
    const base::Rect damage{.x = 12, .y = 20, .width = 4, .height = 4};
    painted.paint(damage);
    const base::PixelBuffer& buffer = painted.buffer;
    CHECK_EQUAL(buffer.pixel(12, 20), black);
    CHECK_EQUAL(buffer.pixel(15, 23), black);
    CHECK_EQUAL(buffer.pixel(11, 20), red);
    CHECK_EQUAL(buffer.pixel(16, 20), red);
    CHECK_EQUAL(buffer.pixel(12, 19), red);
    CHECK_EQUAL(buffer.pixel(12, 24), red);
    for (const base::Rect& changed : painted.buffer.takeDamage()) {
        CHECK(base::intersection(changed, damage) == changed);
    }
    painted.paint({.x = 100, .y = 0, .width = 10, .height = 10});
    painted.paint({.x = -20, .y = -20, .width = 10, .height = 10});
    CHECK(painted.buffer.takeDamage().empty());
}

// A rect repainted over a painted buffer gives the same pixels as the whole painted once: a glyph across its edge is
// clipped, not mixed in twice, whether the edge cuts its partly covered rows or its columns.
TEST(rasterRepaintsARectAsTheWholeWouldBe) {
    PaintedPage painted(u"<p>X</p>");
    painted.paintAll();
    const std::vector<base::Pixel> whole = pixelsOf(painted.buffer);
    for (const base::Rect damage :
         {base::Rect{.x = 0, .y = 10, .width = 100, .height = 7}, base::Rect{.x = 10, .y = 0, .width = 5, .height = 80},
          base::Rect{.x = 0, .y = 32, .width = 100, .height = 1},
          base::Rect{.x = 8, .y = 16, .width = 1, .height = 1}}) {
        painted.paint(damage);
        CHECK(pixelsOf(painted.buffer) == whole);
    }
}

// The runs crossing the rect's rows are found and drawn, the second paragraph's (its baseline at row 61) as the
// first's; which runs are looked at is display_list_test's glyphRunsCrossing.
TEST(rasterDrawsTheRunsCrossingTheRect) {
    PaintedPage painted(u"<p>X</p><p>X</p>");
    painted.paint({.x = 0, .y = 50, .width = 100, .height = 20});
    CHECK_EQUAL(painted.buffer.pixel(8, 50), black);
    CHECK_EQUAL(painted.buffer.pixel(8, 20), red);
    PaintedPage first(u"<p>X</p><p>X</p>");
    first.paint({.x = 0, .y = 0, .width = 100, .height = 40});
    CHECK_EQUAL(first.buffer.pixel(8, 20), black);
    CHECK_EQUAL(first.buffer.pixel(8, 50), red);
}

// The page point at the buffer's top-left moves everything: from (5, 10) the square's top-left at (8, 17) is at
// (3, 7), and the page's top rows are off the buffer.
TEST(rasterMovesThePageByTheOrigin) {
    PaintedPage painted(u"<p>X</p>");
    painted.paint(painted.buffer.bounds(), {.x = 5, .y = 10});
    CHECK_EQUAL(painted.buffer.pixel(3, 7), black);
    CHECK_EQUAL(painted.buffer.pixel(18, 21), black);
    CHECK_EQUAL(painted.buffer.pixel(2, 10), white);
    CHECK_EQUAL(painted.buffer.pixel(19, 10), white);
    CHECK_EQUAL(painted.buffer.pixel(3, 23), white);
}

// A run naming a face the fonts do not have draws nothing: the canvas alone.
TEST(rasterSkipsARunWhoseFaceIsGone) {
    PaintedPage painted(u"<p>X</p>");
    for (paint::GlyphRun& run : painted.list.glyphRuns) {
        run.face = 99;
    }
    painted.paintAll();
    CHECK_EQUAL(painted.buffer.pixel(8, 20), white);
}

// A glyph's own offset moves it down from its baseline: 5 px puts the square's rows at 22 to 36.
TEST(rasterMovesAGlyphByItsOffset) {
    PaintedPage painted(u"<p>X</p>");
    painted.list.glyphs[0].y = 5;
    painted.paintAll();
    CHECK_EQUAL(painted.buffer.pixel(8, 36), black);
    CHECK_EQUAL(painted.buffer.pixel(8, 20), white);
}
