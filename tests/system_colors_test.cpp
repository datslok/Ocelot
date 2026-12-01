#include "test.h"

#include "base/pixel_buffer.h"
#include "css/system_colors.h"

// Chromium's values for the Canvas system colour (docs/research/COLOR_SCHEME.md).
TEST(canvasColourOfEachScheme) {
    CHECK_EQUAL(css::canvasColor(css::ColorScheme::dark), base::rgb(0x12, 0x12, 0x12));
    CHECK_EQUAL(css::canvasColor(css::ColorScheme::light), base::rgb(0xFF, 0xFF, 0xFF));
}

// And for CanvasText, the text on it.
TEST(canvasTextColourOfEachScheme) {
    CHECK_EQUAL(css::canvasTextColor(css::ColorScheme::dark), base::rgb(0xFF, 0xFF, 0xFF));
    CHECK_EQUAL(css::canvasTextColor(css::ColorScheme::light), base::rgb(0x00, 0x00, 0x00));
}

// A page that declares no scheme renders light, whatever the user prefers.
TEST(aPageWithNoSchemeIsLight) {
    CHECK(css::defaultColorScheme == css::ColorScheme::light);
}
