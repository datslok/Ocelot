#include "test.h"

#include "app/picture.h"
#include "base/pixel_buffer.h"
#include "platform/window.h"

namespace {

platform::WindowOptions hiddenWindow() {
    return {.title = "Ocelot test", .width = 320, .height = 200, .hidden = true};
}

} // namespace

TEST(pictureShowsTheBackgroundWhole) {
    platform::Window window(hiddenWindow());
    const platform::BackgroundSettings background{.red = 10, .green = 20, .blue = 30};
    app::Picture picture(window, background);
    picture.showWhole();
    CHECK_EQUAL(picture.pixels().width(), 320);
    CHECK_EQUAL(window.shownPixel(0, 0), base::rgb(10, 20, 30));
    CHECK_EQUAL(window.shownPixel(319, 199), base::rgb(10, 20, 30));
}

TEST(pictureFollowsTheWindowsSize) {
    platform::Window window(hiddenWindow());
    const platform::BackgroundSettings background;
    app::Picture picture(window, background);
    picture.showWhole();
    window.setSize(400, 300);
    picture.showWhole();
    CHECK_EQUAL(picture.pixels().width(), 400);
    CHECK_EQUAL(picture.pixels().height(), 300);
    CHECK_EQUAL(window.shownPixel(399, 299), base::rgb(255, 255, 255));
}

// The background is a live setting: a change is painted at the next showChanges, and nothing else is.
TEST(pictureRepaintsWhenTheBackgroundChanges) {
    platform::Window window(hiddenWindow());
    platform::BackgroundSettings background{.red = 0, .green = 0, .blue = 0};
    app::Picture picture(window, background);
    picture.showWhole();
    CHECK(!picture.showChanges());
    background.green = 255;
    CHECK(picture.showChanges());
    CHECK_EQUAL(window.shownPixel(100, 100), base::rgb(0, 255, 0));
    CHECK(!picture.showChanges());
}
