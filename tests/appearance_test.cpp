#include "test.h"

#include "app/appearance.h"
#include "base/pixel_buffer.h"

// Chromium's values for the Canvas system colour (docs/research/COLOR_SCHEME.md).
TEST(canvasColourOfEachScheme) {
    CHECK_EQUAL(app::canvasColor(app::ColorScheme::dark), base::rgb(0x12, 0x12, 0x12));
    CHECK_EQUAL(app::canvasColor(app::ColorScheme::light), base::rgb(0xFF, 0xFF, 0xFF));
}

TEST(darkIsTheDefaultScheme) {
    CHECK(app::AppearanceSettings{}.colorScheme == app::ColorScheme::dark);
}
