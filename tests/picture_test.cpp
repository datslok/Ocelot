#include "test.h"

#include "ahem_font_files.h"

#include "app/appearance.h"
#include "app/page_view.h"
#include "app/picture.h"
#include "base/pixel_buffer.h"
#include "css/style_settings.h"
#include "dom/document.h"
#include "html/tree_builder.h"
#include "platform/window.h"
#include "text/text_settings.h"

#include <memory>
#include <string_view>
#include <utility>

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
