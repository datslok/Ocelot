#pragma once

#include <compare>
#include <cstdint>
#include <string>

namespace layout {

/*
 * A length in 1/64 px in a saturating 32-bit integer, as Blink's LayoutUnit and Ladybird's CSSPixels
 * (docs/research/FIRST_LAYOUT.md): the same result on every machine and compiler (rule 10), a power of two so
 * converting is a shift, and about 33.5 million px each way before it saturates instead of wrapping.
 */
class LayoutUnit {
public:
    static constexpr int fractionBits = 6;
    static constexpr std::int32_t perPixel = 1 << fractionBits;

    constexpr LayoutUnit() = default;

    static constexpr LayoutUnit fromRaw(std::int32_t raw) {
        LayoutUnit unit;
        unit.value = raw;
        return unit;
    }

    static constexpr LayoutUnit fromInt(int pixels) {
        return fromRaw(clamped(static_cast<std::int64_t>(pixels) * perPixel));
    }

    // Truncated toward zero, as Blink's LayoutUnit(float); NaN is 0, beyond the range saturates.
    static LayoutUnit fromPixels(float pixels);

    constexpr std::int32_t raw() const {
        return value;
    }
    constexpr double toPixels() const {
        return static_cast<double>(value) / perPixel;
    }
    // To the nearest whole pixel, halves up (toward +infinity), as Blink's LayoutUnit::Round: where paint snaps it.
    constexpr std::int32_t round() const {
        return static_cast<std::int32_t>((static_cast<std::int64_t>(value) + perPixel / 2) >> fractionBits);
    }

    constexpr LayoutUnit operator+(LayoutUnit other) const {
        return fromRaw(clamped(static_cast<std::int64_t>(value) + other.value));
    }
    constexpr LayoutUnit operator-(LayoutUnit other) const {
        return fromRaw(clamped(static_cast<std::int64_t>(value) - other.value));
    }
    constexpr LayoutUnit& operator+=(LayoutUnit other) {
        return *this = *this + other;
    }

    constexpr auto operator<=>(const LayoutUnit&) const = default;

private:
    static constexpr std::int32_t clamped(std::int64_t raw) {
        if (raw > INT32_MAX) {
            return INT32_MAX;
        }
        if (raw < INT32_MIN) {
            return INT32_MIN;
        }
        return static_cast<std::int32_t>(raw);
    }

    std::int32_t value = 0;
};

// Exactly, as a decimal with no trailing zeros: 21.4375, -1.5, 0.015625, 0.
std::string toString(LayoutUnit unit);

} // namespace layout
