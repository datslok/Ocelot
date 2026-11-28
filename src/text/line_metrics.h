#pragma once

#include "text/font.h"

#include <compare>
#include <cstdint>

// A line's height and baseline for `line-height: normal` from the font's metrics (docs/research/PARAGRAPH.md).
namespace text {

// Font units, typed as DirectWrite's DWRITE_FONT_METRICS types them, so the two compare field by field.
struct FontLineMetrics {
    std::uint16_t ascent = 0;
    std::uint16_t descent = 0;
    std::int16_t lineGap = 0;

    auto operator<=>(const FontLineMetrics&) const = default;
};

// Whole pixels: the line's top to its baseline, the baseline to its bottom, and the line's height.
struct PixelLineMetrics {
    int ascent = 0;
    int descent = 0;
    int lineHeight = 0;

    auto operator<=>(const PixelLineMetrics&) const = default;
};

// What DirectWrite gives for the font, which Chromium, Firefox and WebKit on Windows all take, not CSS Inline 3's
// sTypo values.
FontLineMetrics fontLineMetrics(const Font& font);

// At a font size in pixels, each part scaled and rounded alone as Blink, so the line height is a whole pixel count.
PixelLineMetrics pixelLineMetrics(const FontLineMetrics& metrics, std::uint16_t unitsPerEm, float pixelSize);

} // namespace text
