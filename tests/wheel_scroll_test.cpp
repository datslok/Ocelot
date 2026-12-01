#include "test.h"

#include "app/scroll_settings.h"
#include "app/wheel_scroll.h"
#include "paint/raster.h"
#include "platform/input.h"
#include "platform/wheel_setting.h"

#include <limits>

// A wheel's notches as px, as Chromium on Windows (docs/research/SCROLLING.md): 100/3 px a system line or character,
// in a window 200 px tall.

namespace {

const app::ScrollSettings defaults;

paint::PageOrigin at(int x, int y) {
    return {.x = x, .y = y};
}

// What one event scrolls with a fresh carry.
paint::PageOrigin once(platform::WheelEvent event, platform::WheelSetting setting = {},
                       const app::ScrollSettings& settings = defaults) {
    app::WheelScroll wheel;
    return wheel.distance(event, setting, 200, settings);
}

} // namespace

// Windows' default 3 lines a notch: 100 px; away from the user scrolls up.
TEST(wheelNotchScrollsAHundredPixels) {
    CHECK(once({.y = -1}) == at(0, 100));
    CHECK(once({.y = 1}) == at(0, -100));
    CHECK(once({.y = -2.5f}) == at(0, 250));
}

// The system's lines a notch: 6 lines 200 px, 0 nothing.
TEST(wheelFollowsTheSystemsLines) {
    CHECK(once({.y = -1}, {.lines = 6}) == at(0, 200));
    CHECK(once({.y = -1}, {.lines = 0}) == at(0, 0));
}

// Across, the system's characters a notch, not its lines.
TEST(wheelTiltFollowsTheSystemsCharacters) {
    CHECK(once({.x = 1}, {.lines = 6, .characters = 3}) == at(100, 0));
    CHECK(once({.x = -1}, {.lines = 3, .characters = 6}) == at(-200, 0));
}

// A page a notch down when the system says so (0.875 of 200 rows); across still by characters.
TEST(wheelScrollsAPageANotchWhenTheSystemSaysSo) {
    CHECK(once({.y = -1}, {.pages = true}) == at(0, 175));
    CHECK(once({.y = 2}, {.pages = true}) == at(0, -350));
    CHECK(once({.x = 1, .y = -1}, {.pages = true}) == at(100, 175));
}

// scroll.wheelNotch is a notch's px at 3 lines.
TEST(wheelNotchIsASetting) {
    app::ScrollSettings settings;
    settings.wheelNotch = 50;
    CHECK(once({.y = -1}, {}, settings) == at(0, 50));
    CHECK(once({.y = -1}, {.lines = 6}, settings) == at(0, 100));
}

// Fractions of a px wait for the next event: an eighth of a notch is 12.5 px, so 12 then 13; one character a notch
// is 33.3 px, so 33, 33, 34.
TEST(wheelCarriesFractionsOfAPixel) {
    app::WheelScroll wheel;
    CHECK(wheel.distance({.y = -0.125f}, {}, 200, defaults) == at(0, 12));
    CHECK(wheel.distance({.y = -0.125f}, {}, 200, defaults) == at(0, 13));
    app::WheelScroll across;
    const platform::WheelSetting oneCharacter{.characters = 1};
    CHECK(across.distance({.x = 1}, oneCharacter, 200, defaults) == at(33, 0));
    CHECK(across.distance({.x = 1}, oneCharacter, 200, defaults) == at(33, 0));
    CHECK(across.distance({.x = 1}, oneCharacter, 200, defaults) == at(34, 0));
}

// A wheel event that is not a number scrolls nothing and leaves the carry, so the next notch is whole again.
TEST(wheelIgnoresANonFiniteTurn) {
    app::WheelScroll wheel;
    CHECK(wheel.distance({.y = std::numeric_limits<float>::infinity()}, {}, 200, defaults) == at(0, 0));
    CHECK(wheel.distance({.x = std::numeric_limits<float>::quiet_NaN()}, {}, 200, defaults) == at(0, 0));
    CHECK(wheel.distance({.y = -1}, {}, 200, defaults) == at(0, 100));
}

// Windows' numbers: WHEEL_PAGESCROLL lines a page a notch, the rest as given, capped at 10000.
TEST(wheelSettingFromWindowsNumbers) {
    CHECK(platform::wheelSettingFrom(3, 3) == platform::WheelSetting{});
    CHECK(platform::wheelSettingFrom(0, 7) == (platform::WheelSetting{.lines = 0, .characters = 7}));
    CHECK(platform::wheelSettingFrom(std::numeric_limits<unsigned>::max(), 3).pages);
    CHECK(!platform::wheelSettingFrom(std::numeric_limits<unsigned>::max() - 1, 3).pages);
    CHECK(platform::wheelSettingFrom(20000, 20000) == (platform::WheelSetting{.lines = 10000, .characters = 10000}));
}

// The system's setting, whatever the user chose: within the control panel's range, or a page a notch.
TEST(systemWheelSettingIsSane) {
    const platform::WheelSetting setting = platform::systemWheelSetting();
    CHECK(setting.lines >= 0 && setting.lines <= 10000);
    CHECK(setting.characters >= 0 && setting.characters <= 10000);
}
