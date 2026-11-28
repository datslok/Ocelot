#include "test.h"

#include "app/appearance.h"
#include "base/pixel_buffer.h"

// Chromium's values for the Canvas system colour (docs/research/COLOR_SCHEME.md).
TEST(canvasColourOfEachScheme) {
    CHECK_EQUAL(app::canvasColor(app::ColorScheme::dark), base::rgb(0x12, 0x12, 0x12));
    CHECK_EQUAL(app::canvasColor(app::ColorScheme::light), base::rgb(0xFF, 0xFF, 0xFF));
}

// And for CanvasText, the text on it.
TEST(canvasTextColourOfEachScheme) {
    CHECK_EQUAL(app::canvasTextColor(app::ColorScheme::dark), base::rgb(0xFF, 0xFF, 0xFF));
    CHECK_EQUAL(app::canvasTextColor(app::ColorScheme::light), base::rgb(0x00, 0x00, 0x00));
}

TEST(darkIsTheDefaultScheme) {
    CHECK(app::AppearanceSettings{}.colorScheme == app::ColorScheme::dark);
}
