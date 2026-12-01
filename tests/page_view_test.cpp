#include "test.h"

#include "ahem_font_files.h"

#include "app/page_view.h"
#include "base/pixel_buffer.h"
#include "base/rect.h"
#include "css/style_settings.h"
#include "css/system_colors.h"
#include "dom/document.h"
#include "html/tree_builder.h"
#include "paint/raster.h"
#include "text/text_settings.h"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

// A page as the window shows it: laid out at the buffer's size, again only when that changes, and painted from its
// display list (docs/research/FIRST_LAYOUT.md). Ahem's "X" at 16 px in p is the square from (8, 17) to (23, 31).

namespace {

constexpr base::Pixel white = base::rgb(0xFF, 0xFF, 0xFF);
constexpr base::Pixel black = base::rgb(0, 0, 0);
constexpr base::Pixel red = base::rgb(0xFF, 0, 0);
constexpr base::Pixel darkCanvas = base::rgb(0x12, 0x12, 0x12);

// A page that supports both schemes (https://html.spec.whatwg.org/multipage/semantics.html#meta-color-scheme).
constexpr std::u16string_view bothSchemes = u"<meta name=color-scheme content='light dark'><p>X</p>";

const css::StyleSettings styleSettings;
const text::TextSettings textSettings;

std::unique_ptr<dom::Document> parsed(std::u16string_view markup) {
    auto document = std::make_unique<dom::Document>();
    html::parseDocument(markup, *document, false);
    return document;
}

// A page view of markup, or of none, for a user preferring dark (the default), its faces Ahem, and a buffer filled red
// so what it leaves shows.
struct ViewedPage {
    explicit ViewedPage(std::unique_ptr<dom::Document> document, int width = 100, int height = 80)
        : page(std::move(document), styleSettings, css::ColorScheme::dark, fontFiles, textSettings),
          buffer(width, height) {
        buffer.fill(buffer.bounds(), red);
    }

    void paintAll() {
        page.paint(buffer, buffer.bounds());
    }

    test::AhemFontFiles fontFiles;
    app::PageView page;
    base::PixelBuffer buffer;
};

} // namespace

TEST(pageViewWithoutAPagePaintsNothing) {
    ViewedPage viewed(nullptr);
    CHECK(!viewed.page.hasPage());
    viewed.paintAll();
    CHECK_EQUAL(viewed.buffer.pixel(8, 20), red);
    CHECK_EQUAL(viewed.page.layoutCount(), std::size_t{0});
}

TEST(pageViewPaintsThePage) {
    ViewedPage viewed(parsed(u"<p>X</p>"));
    CHECK(viewed.page.hasPage());
    viewed.paintAll();
    CHECK_EQUAL(viewed.buffer.pixel(0, 0), white);
    CHECK_EQUAL(viewed.buffer.pixel(8, 17), black);
    CHECK_EQUAL(viewed.buffer.pixel(23, 31), black);
    CHECK_EQUAL(viewed.buffer.pixel(24, 20), white);
}

// Only the damage is painted, the rest left as it was.
TEST(pageViewPaintsOnlyTheDamage) {
    ViewedPage viewed(parsed(u"<p>X</p>"));
    viewed.page.paint(viewed.buffer, {.x = 0, .y = 0, .width = 16, .height = 80});
    CHECK_EQUAL(viewed.buffer.pixel(8, 20), black);
    CHECK_EQUAL(viewed.buffer.pixel(16, 20), red);
}

// Painting again at one size reuses the layout; a new width or height lays out again.
TEST(pageViewLaysOutOnlyWhenTheSizeChanges) {
    ViewedPage viewed(parsed(u"<p>X</p>"));
    viewed.paintAll();
    viewed.paintAll();
    viewed.page.paint(viewed.buffer, {.x = 0, .y = 0, .width = 4, .height = 4});
    CHECK_EQUAL(viewed.page.layoutCount(), std::size_t{1});
    viewed.buffer.resize(60, 80);
    viewed.paintAll();
    CHECK_EQUAL(viewed.page.layoutCount(), std::size_t{2});
    viewed.buffer.resize(60, 90);
    viewed.paintAll();
    CHECK_EQUAL(viewed.page.layoutCount(), std::size_t{3});
}

// Lines fill the buffer's width: "X X" fits 100 px (84 inside body's margins) on one line, its second X at 40; at 50
// px (34 inside) the second X wraps to the next line, its square from row 33.
TEST(pageViewWrapsToTheBufferWidth) {
    ViewedPage wide(parsed(u"<p>X X</p>"));
    wide.paintAll();
    CHECK_EQUAL(wide.buffer.pixel(40, 20), black);
    ViewedPage narrow(parsed(u"<p>X X</p>"), 50, 80);
    narrow.paintAll();
    CHECK_EQUAL(narrow.buffer.pixel(40, 20), white);
    CHECK_EQUAL(narrow.buffer.pixel(8, 40), black);
}

// A page declaring no scheme stays light for a user who prefers dark (docs/research/COLOR_SCHEME.md).
TEST(pageViewKeepsAPageDeclaringNoSchemeLight) {
    ViewedPage viewed(parsed(u"<p>X</p>"));
    viewed.paintAll();
    CHECK_EQUAL(viewed.buffer.pixel(0, 0), white);
    CHECK_EQUAL(viewed.buffer.pixel(8, 17), black);
}

// A page supporting dark takes the user's dark: the dark Canvas, CanvasText white.
TEST(pageViewPaintsAPageSupportingDarkInTheUsersDark) {
    ViewedPage viewed(parsed(bothSchemes));
    viewed.paintAll();
    CHECK_EQUAL(viewed.buffer.pixel(0, 0), darkCanvas);
    CHECK_EQUAL(viewed.buffer.pixel(8, 17), white);
    CHECK_EQUAL(viewed.buffer.pixel(24, 20), darkCanvas);
}

// A new preference the page supports restyles it and lays it out once more; the same one again does nothing.
TEST(pageViewFollowsASchemeThePageSupports) {
    ViewedPage viewed(parsed(bothSchemes));
    viewed.paintAll();
    CHECK(!viewed.page.followColorScheme(css::ColorScheme::dark));
    CHECK(viewed.page.followColorScheme(css::ColorScheme::light));
    viewed.paintAll();
    CHECK_EQUAL(viewed.buffer.pixel(0, 0), white);
    CHECK_EQUAL(viewed.buffer.pixel(8, 17), black);
    CHECK_EQUAL(viewed.page.layoutCount(), std::size_t{2});
    CHECK(!viewed.page.followColorScheme(css::ColorScheme::light));
}

// A preference that leaves the used scheme as it was costs nothing: no restyle, no layout. Nor with no page.
TEST(pageViewIgnoresASchemeThatChangesNothing) {
    ViewedPage viewed(parsed(u"<p>X</p>"));
    viewed.paintAll();
    CHECK(!viewed.page.followColorScheme(css::ColorScheme::light));
    viewed.paintAll();
    CHECK_EQUAL(viewed.page.layoutCount(), std::size_t{1});
    ViewedPage none(nullptr);
    CHECK(!none.page.followColorScheme(css::ColorScheme::light));
}

namespace {

// A scroll position, which the CHECK macro cannot take in braces.
paint::PageOrigin at(int x, int y) {
    return {.x = x, .y = y};
}

// Ten paragraphs of one X: the root ends at 32 × 10 + 16 = 336, so a 100 by 80 buffer scrolls down to 256.
std::unique_ptr<dom::Document> tenParagraphs() {
    std::u16string markup;
    for (int index = 0; index < 10; ++index) {
        markup += u"<p>X</p>";
    }
    return parsed(markup);
}

} // namespace

// The buffer shows the page from the scroll position: scrolled down 17, the first X's square (wholly black on rows 17
// to 31, its edge rows grey) is wholly black on rows 0 to 14, the second's (49 to 63) on 32 to 46, white between.
TEST(pageViewPaintsFromTheScrollPosition) {
    ViewedPage viewed(tenParagraphs());
    viewed.paintAll();
    CHECK(viewed.page.scrollTo(at(0, 17)));
    CHECK(viewed.page.scrollPosition() == at(0, 17));
    viewed.paintAll();
    CHECK_EQUAL(viewed.buffer.pixel(8, 0), black);
    CHECK_EQUAL(viewed.buffer.pixel(8, 14), black);
    CHECK_EQUAL(viewed.buffer.pixel(8, 16), white);
    CHECK_EQUAL(viewed.buffer.pixel(8, 30), white);
    CHECK_EQUAL(viewed.buffer.pixel(8, 32), black);
    CHECK_EQUAL(viewed.buffer.pixel(8, 46), black);
    CHECK_EQUAL(viewed.page.layoutCount(), std::size_t{1});
}

// Clamped between 0 and the scrolling area less the viewport, in each axis: down to 256 here, and across to 168 for a
// pre of 20 Ahem characters at 13 px from body's 8 (268 wide). Scrolling to where it is moves nothing.
TEST(pageViewClampsTheScrollPosition) {
    ViewedPage tall(tenParagraphs());
    tall.paintAll();
    CHECK(tall.page.maxScrollPosition() == at(0, 256));
    CHECK(tall.page.scrollTo(at(-5, 1000)));
    CHECK(tall.page.scrollPosition() == at(0, 256));
    CHECK(!tall.page.scrollTo(at(0, 256)));
    CHECK(tall.page.scrollTo(at(0, -1)));
    CHECK(tall.page.scrollPosition() == at(0, 0));
    ViewedPage wide(parsed(u"<pre>XXXXXXXXXXXXXXXXXXXX</pre>"));
    wide.paintAll();
    CHECK(wide.page.maxScrollPosition() == at(168, 0));
    CHECK(wide.page.scrollTo(at(500, 7)));
    CHECK(wide.page.scrollPosition() == at(168, 0));
}

// Before the first layout nothing is known of the page's size, so a position is kept and clamped by the layout; a
// layout at a new size clamps again, as Chromium and Firefox: 200 rows tall, it scrolls down to 136 only.
TEST(pageViewClampsTheScrollPositionAtEachLayout) {
    ViewedPage viewed(tenParagraphs());
    CHECK(viewed.page.scrollTo(at(-3, 1000)));
    CHECK(viewed.page.scrollPosition() == at(0, 1000));
    viewed.paintAll();
    CHECK(viewed.page.scrollPosition() == at(0, 256));
    viewed.buffer.resize(100, 200);
    viewed.paintAll();
    CHECK(viewed.page.maxScrollPosition() == at(0, 136));
    CHECK(viewed.page.scrollPosition() == at(0, 136));
}

// Another document starts at its top, as a page newly loaded.
TEST(pageViewShowsANewPageFromItsTop) {
    ViewedPage viewed(tenParagraphs());
    viewed.paintAll();
    CHECK(viewed.page.scrollTo(at(0, 40)));
    viewed.page.show(tenParagraphs(), css::ColorScheme::dark);
    CHECK(viewed.page.scrollPosition() == at(0, 0));
    CHECK(viewed.page.maxScrollPosition() == at(0, 0));
}

// Without a page there is nothing to scroll.
TEST(pageViewWithoutAPageDoesNotScroll) {
    ViewedPage viewed(nullptr);
    viewed.paintAll();
    CHECK(!viewed.page.scrollTo(at(0, 10)));
    CHECK(viewed.page.scrollPosition() == at(0, 0));
}
