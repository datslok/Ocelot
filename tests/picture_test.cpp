#include "test.h"

#include "ahem_font_files.h"

#include "app/appearance.h"
#include "app/page_view.h"
#include "app/picture.h"
#include "base/pixel_buffer.h"
#include "css/style_settings.h"
#include "dom/document.h"
#include "html/tree_builder.h"
#include "paint/raster.h"
#include "platform/window.h"
#include "text/text_settings.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What the window shows: the page in its used scheme (light unless it supports the user's), or without one the user's
// scheme's canvas.

namespace {

platform::WindowOptions hiddenWindow() {
    return {.title = "Ocelot test", .width = 320, .height = 200, .hidden = true};
}

constexpr base::Pixel dark = base::rgb(0x12, 0x12, 0x12);
constexpr base::Pixel white = base::rgb(0xFF, 0xFF, 0xFF);
constexpr base::Pixel black = base::rgb(0, 0, 0);

const css::StyleSettings styleSettings;
const text::TextSettings textSettings;

std::unique_ptr<dom::Document> parsed(std::u16string_view markup) {
    auto document = std::make_unique<dom::Document>();
    html::parseDocument(markup, *document, false);
    return document;
}

// A page view of markup, or of no page, for a user preferring dark (the default), its faces Ahem.
struct ShownPage {
    explicit ShownPage(std::unique_ptr<dom::Document> document)
        : page(std::move(document), styleSettings, css::ColorScheme::dark, fontFiles, textSettings) {}

    test::AhemFontFiles fontFiles;
    app::PageView page;
};

} // namespace

TEST(pictureShowsTheSchemesCanvasWhole) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    ShownPage none(nullptr);
    app::Picture picture(window, appearance, none.page);
    picture.showWhole();
    CHECK_EQUAL(picture.pixels().width(), 320);
    CHECK_EQUAL(window.shownPixel(0, 0), dark);
    CHECK_EQUAL(window.shownPixel(319, 199), dark);
}

TEST(pictureFollowsTheWindowsSize) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    ShownPage none(nullptr);
    app::Picture picture(window, appearance, none.page);
    picture.showWhole();
    window.setSize(400, 300);
    picture.showWhole();
    CHECK_EQUAL(picture.pixels().width(), 400);
    CHECK_EQUAL(picture.pixels().height(), 300);
    CHECK_EQUAL(window.shownPixel(399, 299), dark);
}

// The scheme is a live setting: a change is painted at the next showChanges, and nothing else is.
TEST(pictureRepaintsWhenTheSchemeChanges) {
    platform::Window window(hiddenWindow());
    app::AppearanceSettings appearance;
    ShownPage none(nullptr);
    app::Picture picture(window, appearance, none.page);
    picture.showWhole();
    CHECK(!picture.showChanges());
    appearance.colorScheme = css::ColorScheme::light;
    CHECK(picture.showChanges());
    CHECK_EQUAL(window.shownPixel(100, 100), white);
    CHECK(!picture.showChanges());
}

// A page shows on its own canvas, light as it declares no scheme, though the user's is dark: Ahem's "X" from (8, 17)
// to (23, 31).
TEST(pictureShowsThePage) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    ShownPage shown(parsed(u"<p>X</p>"));
    app::Picture picture(window, appearance, shown.page);
    picture.showWhole();
    CHECK_EQUAL(window.shownPixel(0, 0), white);
    CHECK_EQUAL(window.shownPixel(319, 199), white);
    CHECK_EQUAL(window.shownPixel(8, 17), black);
    CHECK_EQUAL(window.shownPixel(23, 31), black);
}

// The user's scheme does not reach a page that declares none: a change shows nothing new.
TEST(pictureKeepsThePageLightWhenTheSchemeChanges) {
    platform::Window window(hiddenWindow());
    app::AppearanceSettings appearance;
    appearance.colorScheme = css::ColorScheme::light;
    ShownPage shown(parsed(u"<p>X</p>"));
    app::Picture picture(window, appearance, shown.page);
    picture.showWhole();
    appearance.colorScheme = css::ColorScheme::dark;
    CHECK(!picture.showChanges());
    CHECK_EQUAL(window.shownPixel(100, 100), white);
}

// A resized window lays the page out at its new width: "X X" fits 320 px on one line, its second X at 40, and at 50 px
// (34 px inside body's margins) the second X goes to the next line, its square from row 33.
TEST(pictureLaysThePageOutAgainWhenResized) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    ShownPage shown(parsed(u"<p>X X</p>"));
    app::Picture picture(window, appearance, shown.page);
    picture.showWhole();
    CHECK_EQUAL(window.shownPixel(40, 20), black);
    window.setSize(50, 200);
    picture.showWhole();
    CHECK_EQUAL(window.shownPixel(40, 20), white);
    CHECK_EQUAL(window.shownPixel(8, 40), black);
}

// A page supporting both schemes follows a change of the user's at the next showChanges, repainted whole.
TEST(pictureRepaintsAPageFollowingTheScheme) {
    platform::Window window(hiddenWindow());
    app::AppearanceSettings appearance;
    ShownPage shown(parsed(u"<meta name=color-scheme content='light dark'><p>X</p>"));
    app::Picture picture(window, appearance, shown.page);
    picture.showWhole();
    CHECK_EQUAL(window.shownPixel(100, 100), dark);
    appearance.colorScheme = css::ColorScheme::light;
    CHECK(picture.showChanges());
    CHECK_EQUAL(window.shownPixel(100, 100), white);
    CHECK_EQUAL(window.shownPixel(8, 17), black);
    CHECK(!picture.showChanges());
}

// A whole repaint, as after a resize, takes a new scheme too, though showChanges has not run since.
TEST(pictureShowsTheSchemeWhenPaintedWhole) {
    platform::Window window(hiddenWindow());
    app::AppearanceSettings appearance;
    ShownPage shown(parsed(u"<meta name=color-scheme content='light dark'><p>X</p>"));
    app::Picture picture(window, appearance, shown.page);
    picture.showWhole();
    appearance.colorScheme = css::ColorScheme::light;
    picture.showWhole();
    CHECK_EQUAL(window.shownPixel(100, 100), white);
}

namespace {

// A page scrolling both ways in a 320 by 200 window, with something to see wherever it is scrolled: a pre of 40
// lines of 100 Ahem characters (1308 by 546 with its margins), X where (7i + 3k) mod 5 < 2 for character i of line k,
// else a space. Its pattern repeats every 65 px both ways, which no distance tested is a multiple of, so pixels moved
// wrongly show.
std::u16string wideAndTall() {
    std::u16string markup = u"<pre>";
    for (int line = 0; line < 40; ++line) {
        for (int character = 0; character < 100; ++character) {
            markup += (7 * character + 3 * line) % 5 < 2 ? u'X' : u' ';
        }
        markup += u'\n';
    }
    return markup + u"</pre>";
}

// Whether two buffers hold the same pixels.
bool samePixels(const base::PixelBuffer& one, const base::PixelBuffer& other) {
    if (one.width() != other.width() || one.height() != other.height()) {
        return false;
    }
    for (int y = 0; y < one.height(); ++y) {
        if (!std::ranges::equal(one.row(y), other.row(y))) {
            return false;
        }
    }
    return true;
}

// The page painted whole at position into a buffer of the window's size, as a fresh view paints it.
base::PixelBuffer paintedWholeAt(paint::PageOrigin position) {
    ShownPage reference(parsed(wideAndTall()));
    base::PixelBuffer buffer(320, 200);
    reference.page.scrollTo(position);
    reference.page.paint(buffer, buffer.bounds());
    return buffer;
}

// The page shown from (100, 100), then scrolled through each position in one turn of the loop and shown: the pixels
// it painted for that, checking the picture is the page painted whole where it ended.
std::int64_t pixelsPaintedScrollingTo(std::initializer_list<paint::PageOrigin> positions) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    ShownPage shown(parsed(wideAndTall()));
    app::Picture picture(window, appearance, shown.page);
    picture.showWhole();
    CHECK(picture.scrollTo({.x = 100, .y = 100}));
    picture.showChanges();
    const std::int64_t before = shown.page.paintedPixels();
    for (const paint::PageOrigin position : positions) {
        CHECK(picture.scrollTo(position));
        CHECK(picture.scrollPosition() == position);
    }
    picture.showChanges();
    CHECK(!picture.showChanges());
    CHECK(samePixels(picture.pixels(), paintedWholeAt(*(positions.end() - 1))));
    return shown.page.paintedPixels() - before;
}

std::int64_t pixelsPaintedScrollingTo(paint::PageOrigin position) {
    return pixelsPaintedScrollingTo({position});
}

paint::PageOrigin at(int x, int y) {
    return {.x = x, .y = y};
}

} // namespace

// A scroll moves the kept pixels and paints only the strips it uncovered: 40 rows of 320, 30 columns of 200, or both,
// the columns over the rows left (30 × 160). The result is the page painted whole there, pixel for pixel.
TEST(pictureScrollPaintsOnlyWhatItUncovers) {
    CHECK_EQUAL(pixelsPaintedScrollingTo(at(100, 140)), std::int64_t{40 * 320});
    CHECK_EQUAL(pixelsPaintedScrollingTo(at(100, 60)), std::int64_t{40 * 320});
    CHECK_EQUAL(pixelsPaintedScrollingTo(at(130, 100)), std::int64_t{30 * 200});
    CHECK_EQUAL(pixelsPaintedScrollingTo(at(70, 100)), std::int64_t{30 * 200});
    CHECK_EQUAL(pixelsPaintedScrollingTo(at(130, 140)), std::int64_t{40 * 320 + 30 * 160});
    CHECK_EQUAL(pixelsPaintedScrollingTo(at(70, 60)), std::int64_t{40 * 320 + 30 * 160});
}

// Scrolls in one turn of the loop move the picture once, by their sum, as Chromium merges wheel events before a
// frame: 20 rows then 20 more paint 40 rows once; there and back paints nothing.
TEST(pictureMovesOnceATurn) {
    CHECK_EQUAL(pixelsPaintedScrollingTo({at(100, 120), at(100, 140)}), std::int64_t{40 * 320});
    CHECK_EQUAL(pixelsPaintedScrollingTo({at(100, 160), at(100, 100)}), std::int64_t{0});
}

// Once the strips reach half the window (32000 pixels) it is painted whole, as Gecko did: 99 rows are a strip, 100
// rows or 160 columns the whole 64000.
TEST(pictureScrollPastHalfTheWindowPaintsWhole) {
    CHECK_EQUAL(pixelsPaintedScrollingTo(at(100, 199)), std::int64_t{99 * 320});
    CHECK_EQUAL(pixelsPaintedScrollingTo(at(100, 200)), std::int64_t{320 * 200});
    CHECK_EQUAL(pixelsPaintedScrollingTo(at(260, 100)), std::int64_t{320 * 200});
}

// The picture moves at the next showChanges, not before (row 5 shows page row 45 after, an X), and every pixel
// moved, so the window is shown whole.
TEST(pictureShowsAScrollWhole) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    ShownPage shown(parsed(wideAndTall()));
    app::Picture picture(window, appearance, shown.page);
    picture.showWhole();
    CHECK(picture.scrollTo({.x = 0, .y = 40}));
    CHECK(picture.pixels().pixel(8, 5) == window.shownPixel(8, 5));
    CHECK(picture.showChanges());
    for (const auto& [x, y] : std::vector<std::pair<int, int>>{{0, 0}, {8, 5}, {319, 100}, {8, 199}}) {
        CHECK_EQUAL(window.shownPixel(x, y), picture.pixels().pixel(x, y));
    }
}
