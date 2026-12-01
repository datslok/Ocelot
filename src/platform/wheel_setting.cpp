#include "platform/wheel_setting.h"

#include <windows.h>

#include <algorithm>
#include <limits>

namespace platform {

namespace {

constexpr unsigned mostNotchUnits = 10000;

// One of Windows' wheel settings, or fallback when it cannot be read.
UINT readSetting(UINT action, UINT fallback) {
    UINT value = 0;
    if (SystemParametersInfoW(action, 0, &value, 0) == 0) {
        return fallback;
    }
    return value;
}

} // namespace

WheelSetting wheelSettingFrom(unsigned lines, unsigned characters) {
    // WHEEL_PAGESCROLL, spelled out so the rule needs no Windows header to test.
    const bool pages = lines == std::numeric_limits<unsigned>::max();
    return {.lines = pages ? WheelSetting{}.lines : static_cast<int>(std::min(lines, mostNotchUnits)),
            .characters = static_cast<int>(std::min(characters, mostNotchUnits)),
            .pages = pages};
}

WheelSetting systemWheelSetting() {
    static_assert(WHEEL_PAGESCROLL == std::numeric_limits<UINT>::max());
    return wheelSettingFrom(readSetting(SPI_GETWHEELSCROLLLINES, 3), readSetting(SPI_GETWHEELSCROLLCHARS, 1));
}

} // namespace platform
