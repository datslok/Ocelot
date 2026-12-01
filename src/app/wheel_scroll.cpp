#include "app/wheel_scroll.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace app {

namespace {

// count system lines or characters in px: scroll.wheelNotch / 3 each, Chromium's 100/3.
double notchPixels(int count, const ScrollSettings& settings) {
    return count * static_cast<double>(settings.wheelNotch) / 3;
}

// The whole px of what was carried plus pixels, toward zero, carrying the rest; nothing for a wheel gone wrong
// (infinite or not a number), leaving the carry as it was.
int takeWhole(double& carried, double pixels) {
    const double total = carried + pixels;
    if (!std::isfinite(total)) {
        return 0;
    }
    const double whole = std::trunc(total);
    carried = total - whole;
    constexpr double farthest = std::numeric_limits<int>::max();
    return static_cast<int>(std::clamp(whole, -farthest, farthest));
}

} // namespace

paint::PageOrigin WheelScroll::distance(const platform::WheelEvent& event, const platform::WheelSetting& setting,
                                        int windowHeight, const ScrollSettings& settings) {
    const double notchDown = setting.pages ? pageStep(windowHeight, settings) : notchPixels(setting.lines, settings);
    return {.x = takeWhole(carriedX, event.x * notchPixels(setting.characters, settings)),
            .y = takeWhole(carriedY, -event.y * notchDown)};
}

} // namespace app
