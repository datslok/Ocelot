#include "test.h"

#include "app/appearance.h"
#include "app/picture.h"
#include "base/pixel_buffer.h"
#include "platform/window.h"

namespace {

platform::WindowOptions hiddenWindow() {
    return {.title = "Ocelot test", .width = 320, .height = 200, .hidden = true};
}

constexpr base::Pixel dark = base::rgb(0x12, 0x12, 0x12);
constexpr base::Pixel white = base::rgb(0xFF, 0xFF, 0xFF);

} // namespace

TEST(pictureShowsTheSchemesCanvasWhole) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    app::Picture picture(window, appearance);
    picture.showWhole();
    CHECK_EQUAL(picture.pixels().width(), 320);
    CHECK_EQUAL(window.shownPixel(0, 0), dark);
    CHECK_EQUAL(window.shownPixel(319, 199), dark);
}

TEST(pictureFollowsTheWindowsSize) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    app::Picture picture(window, appearance);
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
    app::Picture picture(window, appearance);
    picture.showWhole();
    CHECK(!picture.showChanges());
    appearance.colorScheme = app::ColorScheme::light;
    CHECK(picture.showChanges());
    CHECK_EQUAL(window.shownPixel(100, 100), white);
    CHECK(!picture.showChanges());
}
