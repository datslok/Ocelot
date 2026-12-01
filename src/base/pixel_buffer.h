#pragma once

#include "base/damage.h"
#include "base/rect.h"

#include <cstdint>
#include <span>
#include <vector>

namespace base {

// One pixel as 0x00RRGGBB in a 32-bit value: SDL's XRGB8888, which is also the byte order (B, G, R, unused) of a
// 32-bit Windows bitmap on a little-endian machine, so the screen takes it without conversion.
using Pixel = std::uint32_t;

constexpr Pixel rgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
    return Pixel{red} << 16 | Pixel{green} << 8 | Pixel{blue};
}

// The largest side: Chromium caps a software-drawn window's pixels at 16384 by 8192. A side past it is a caller's
// mistake, which also keeps width times height far from overflowing.
inline constexpr int maxPixelBufferSide = 16384;

// The picture the engine draws into, never SDL's: a hidden window, a headless run and a screenshot read the same
// pixels (docs/research/WINDOW.md). Rows are top-down with no padding. Every change records its rect as damage.
class PixelBuffer {
public:
    PixelBuffer() = default;

    // Black, and wholly damaged. Throws std::invalid_argument for a side below 0 or past maxPixelBufferSide.
    PixelBuffer(int width, int height);

    int width() const {
        return bufferWidth;
    }

    int height() const {
        return bufferHeight;
    }

    Rect bounds() const {
        return Rect{.x = 0, .y = 0, .width = bufferWidth, .height = bufferHeight};
    }

    // Throws std::out_of_range outside the buffer.
    Pixel pixel(int x, int y) const;

    std::span<const Pixel> row(int y) const;

    // A new size, black and wholly damaged: a resized window is repainted whole anyway.
    void resize(int width, int height);

    // Fills the part of rect inside the buffer.
    void fill(Rect rect, Pixel color);

    // Moves every pixel by dx, dy in place, as Windows' ScrollWindowEx moves a window's: pixels moved past an edge are
    // lost, and those uncovered keep what they held for the caller to paint. The whole buffer is damage, as every
    // pixel on screen changed. Cost: one move of the pixels kept.
    void shift(int dx, int dy);

    // width pixels of row y from x, to change, recorded as damage so no change goes unshown. Throws
    // std::out_of_range unless they lie inside the buffer: callers clip first.
    std::span<Pixel> changeRow(int x, int y, int width);

    // The rects changed since the last call.
    std::vector<Rect> takeDamage() {
        return damage.take();
    }

private:
    int bufferWidth = 0;
    int bufferHeight = 0;
    std::vector<Pixel> pixels;
    Damage damage;
};

} // namespace base
