#include "text/draw_glyph.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <stdexcept>

namespace text {

namespace {

// One channel, 0 to 255, at bits shift of the pixel.
std::uint32_t channel(base::Pixel pixel, int shift) {
    return pixel >> shift & 0xFF;
}

// background + (text − background) × coverage / 255, to the nearest: no coverage keeps the background and full
// coverage gives the text exactly. Skia's blitters approximate the division with (coverage + 1) >> 8; the table
// assumes the exact mix.
std::uint32_t mixChannel(std::uint32_t text, std::uint32_t background, std::uint32_t coverage) {
    return (text * coverage + background * (255 - coverage) + 127) / 255;
}

base::Pixel mix(base::Pixel text, base::Pixel background, std::uint32_t coverage) {
    return mixChannel(channel(text, 16), channel(background, 16), coverage) << 16 |
           mixChannel(channel(text, 8), channel(background, 8), coverage) << 8 |
           mixChannel(channel(text, 0), channel(background, 0), coverage);
}

} // namespace

void drawGlyphMask(base::PixelBuffer& buffer, const GlyphMask& mask, std::int32_t penX, std::int32_t penY,
                   base::Pixel color, const GammaTable& table) {
    drawGlyphMask(buffer, mask, penX, penY, color, table, buffer.bounds());
}

void drawGlyphMask(base::PixelBuffer& buffer, const GlyphMask& mask, std::int32_t penX, std::int32_t penY,
                   base::Pixel color, const GammaTable& table, base::Rect clip) {
    if (mask.width < 0 || mask.height < 0 ||
        mask.coverage.size() != static_cast<std::size_t>(mask.width) * static_cast<std::size_t>(mask.height)) {
        throw std::invalid_argument("a glyph mask's coverage does not match its size");
    }
    // In 64 bits: pen positions come from layout, and a sum past the int range must clip, not wrap.
    const std::int64_t left = std::int64_t{penX} + mask.left;
    const std::int64_t top = std::int64_t{penY} + mask.top;
    const base::Rect bounds = base::intersection(clip, buffer.bounds());
    const std::int64_t firstX = std::max<std::int64_t>(left, bounds.x);
    const std::int64_t firstY = std::max<std::int64_t>(top, bounds.y);
    const std::int64_t endX = std::min<std::int64_t>(left + mask.width, std::int64_t{bounds.x} + bounds.width);
    const std::int64_t endY = std::min<std::int64_t>(top + mask.height, std::int64_t{bounds.y} + bounds.height);
    if (firstX >= endX || firstY >= endY) {
        return;
    }
    const auto width = static_cast<int>(endX - firstX);
    for (std::int64_t y = firstY; y < endY; ++y) {
        const std::size_t maskRow = static_cast<std::size_t>(y - top) * static_cast<std::size_t>(mask.width);
        const auto coverage =
            std::span(mask.coverage)
                .subspan(maskRow + static_cast<std::size_t>(firstX - left), static_cast<std::size_t>(width));
        const std::span<base::Pixel> pixels = buffer.changeRow(static_cast<int>(firstX), static_cast<int>(y), width);
        for (int x = 0; x < width; ++x) {
            pixels[x] = mix(color, pixels[x], table[coverage[x]]);
        }
    }
}

} // namespace text
