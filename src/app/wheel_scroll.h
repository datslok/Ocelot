#pragma once

#include "app/scroll_settings.h"
#include "paint/raster.h"
#include "platform/input.h"
#include "platform/wheel_setting.h"

namespace app {

/*
 * A wheel's notches as whole px to scroll by, as Chromium on Windows (docs/research/SCROLLING.md): the system's lines
 * a notch down, its characters a notch across, each scroll.wheelNotch / 3 px (Chromium's 100/3 a line, so 100 px a
 * notch at Windows' default 3); a page a notch down (pageStep), at most one an event, when the system says so. Away
 * from the user scrolls up. With Shift held and no tilt the vertical turn scrolls across instead, as Chromium and
 * Firefox. Fractions of a px are carried to the next event, so a touchpad's small moves add up. Cost: nothing kept but
 * the two fractions.
 */
class WheelScroll {
public:
    paint::PageOrigin distance(const platform::WheelEvent& event, const platform::WheelSetting& setting,
                               int windowWidth, int windowHeight, const ScrollSettings& settings);

private:
    double carriedX = 0;
    double carriedY = 0;
};

} // namespace app
