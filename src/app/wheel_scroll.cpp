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

// A vertical turn's px along an axis the window is length px long, positive down or right: the system's lines a notch,
// or with a page a notch at most one page an event, as Chromium turns a page scroll into a single page
// (components/input/mouse_wheel_event_queue.cc).
double turnPixels(double turn, int length, const platform::WheelSetting& setting, const ScrollSettings& settings) {
    if (setting.pages) {
        return std::clamp(turn, -1.0, 1.0) * pageStep(length, settings);
    }
    return turn * notchPixels(setting.lines, settings);
}

} // namespace

paint::PageOrigin WheelScroll::distance(const platform::WheelEvent& event, const platform::WheelSetting& setting,
                                        int windowWidth, int windowHeight, const ScrollSettings& settings) {
    const double turn = -event.y;
    // Shift with no tilt turns the wheel sideways, as Chromium (MouseWheelEventQueue) and Firefox
    // (mousewheel.with_shift.action 4) on Windows: towards the user to the right.
    if (event.modifiers.shift && event.x == 0) {
        return {.x = takeWhole(carriedX, turnPixels(turn, windowWidth, setting, settings)), .y = 0};
    }
    return {.x = takeWhole(carriedX, event.x * notchPixels(setting.characters, settings)),
            .y = takeWhole(carriedY, turnPixels(turn, windowHeight, setting, settings))};
}

} // namespace app
