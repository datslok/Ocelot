#pragma once

namespace platform {

// How far the system says a wheel's notch scrolls (docs/research/SCROLLING.md): lines down the page, characters
// across, or a page a notch.
struct WheelSetting {
    int lines = 3;
    int characters = 3;
    bool pages = false;

    bool operator==(const WheelSetting&) const = default;
};

// The setting from Windows' numbers: lines of UINT_MAX (WHEEL_PAGESCROLL) mean a page a notch; each count capped at
// 10000, far past the control panel's 100, so a hand-edited registry cannot overflow a scroll's px.
WheelSetting wheelSettingFrom(unsigned lines, unsigned characters);

/*
 * Windows' setting now (SPI_GETWHEELSCROLLLINES, SPI_GETWHEELSCROLLCHARS), read at each wheel event as Chromium
 * reads it, so a change in the control panel applies at once; WHEEL_PAGESCROLL lines mean a page a notch. When a read
 * fails, Chromium's fallbacks: 3 lines, 1 character. Cost: one system call.
 */
WheelSetting systemWheelSetting();

} // namespace platform
