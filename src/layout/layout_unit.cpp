#include "layout/layout_unit.h"

#include <cmath>
#include <cstdint>

namespace layout {

LayoutUnit LayoutUnit::fromPixels(float pixels) {
    if (std::isnan(pixels)) {
        return {};
    }
    // In double, which holds every int32 and 64 times any float in range exactly.
    const double raw = std::trunc(static_cast<double>(pixels) * perPixel);
    if (raw >= INT32_MAX) {
        return fromRaw(INT32_MAX);
    }
    if (raw <= INT32_MIN) {
        return fromRaw(INT32_MIN);
    }
    return fromRaw(static_cast<std::int32_t>(raw));
}

std::string toString(LayoutUnit unit) {
    const std::int64_t raw = unit.raw();
    const std::uint64_t magnitude = static_cast<std::uint64_t>(raw < 0 ? -raw : raw);
    std::string text = raw < 0 ? "-" : "";
    text += std::to_string(magnitude / LayoutUnit::perPixel);
    // A 64th is 0.015625: six decimal digits hold any fraction exactly.
    std::uint64_t millionths = (magnitude % LayoutUnit::perPixel) * 15625;
    if (millionths == 0) {
        return text;
    }
    std::string digits = std::to_string(millionths);
    digits.insert(0, 6 - digits.size(), '0');
    digits.erase(digits.find_last_not_of('0') + 1);
    return text + "." + digits;
}

} // namespace layout
