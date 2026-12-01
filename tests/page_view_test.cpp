#include "test.h"

#include "ahem_font_files.h"

#include "app/page_view.h"
#include "base/pixel_buffer.h"
#include "base/rect.h"
#include "css/style_settings.h"
#include "css/system_colors.h"
#include "dom/document.h"
#include "html/tree_builder.h"
#include "text/text_settings.h"

#include <memory>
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
