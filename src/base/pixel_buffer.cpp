#include "base/pixel_buffer.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

namespace base {

namespace {

std::size_t indexOf(int x, int y, int width) {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
}

} // namespace

PixelBuffer::PixelBuffer(int width, int height) {
    resize(width, height);
}

Pixel PixelBuffer::pixel(int x, int y) const {
    if (x < 0 || y < 0 || x >= bufferWidth || y >= bufferHeight) {
        throw std::out_of_range("pixel " + std::to_string(x) + ", " + std::to_string(y) + " is outside the buffer");
    }
    return pixels[indexOf(x, y, bufferWidth)];
}

std::span<const Pixel> PixelBuffer::row(int y) const {
    if (y < 0 || y >= bufferHeight) {
        throw std::out_of_range("row " + std::to_string(y) + " is outside the buffer");
    }
    return std::span(pixels).subspan(indexOf(0, y, bufferWidth), static_cast<std::size_t>(bufferWidth));
}

void PixelBuffer::resize(int width, int height) {
    if (width < 0 || height < 0 || width > maxPixelBufferSide || height > maxPixelBufferSide) {
        throw std::invalid_argument("a pixel buffer of " + std::to_string(width) + " by " + std::to_string(height) +
                                    " is outside 0 to " + std::to_string(maxPixelBufferSide));
    }
    bufferWidth = width;
    bufferHeight = height;
    pixels.assign(indexOf(0, height, width), Pixel{0});
    damage.take();
    damage.add(bounds());
}

void PixelBuffer::fill(Rect rect, Pixel color) {
    const Rect inside = intersection(rect, bounds());
    if (inside.isEmpty()) {
        return;
    }
    for (int y = inside.y; y < inside.bottom(); ++y) {
        const auto start = pixels.begin() + static_cast<std::ptrdiff_t>(indexOf(inside.x, y, bufferWidth));
        std::fill(start, start + inside.width, color);
    }
    damage.add(inside);
}

void PixelBuffer::shift(int dx, int dy) {
    damage.add(bounds());
    // Past an edge nothing is kept; checked first, so the absolute values below cannot overflow.
    if (dx <= -bufferWidth || dx >= bufferWidth || dy <= -bufferHeight || dy >= bufferHeight || (dx == 0 && dy == 0)) {
        return;
    }
    const std::size_t keptWidth = static_cast<std::size_t>(bufferWidth - std::abs(dx));
    const int fromX = std::max(-dx, 0);
    const int toX = std::max(dx, 0);
    const int keptRows = bufferHeight - std::abs(dy);
    // Moving down, rows are copied from the bottom, so each is read before it is overwritten; memmove for a row moving
    // across itself.
    for (int index = 0; index < keptRows; ++index) {
        const int toY = dy > 0 ? bufferHeight - 1 - index : index;
        std::memmove(&pixels[indexOf(toX, toY, bufferWidth)], &pixels[indexOf(fromX, toY - dy, bufferWidth)],
                     keptWidth * sizeof(Pixel));
    }
}

std::span<Pixel> PixelBuffer::changeRow(int x, int y, int width) {
    if (x < 0 || y < 0 || width < 0 || y >= bufferHeight || width > bufferWidth - x) {
        throw std::out_of_range("pixels " + std::to_string(x) + " to " + std::to_string(x) + " + " +
                                std::to_string(width) + " of row " + std::to_string(y) + " are outside the buffer");
    }
    damage.add(Rect{.x = x, .y = y, .width = width, .height = 1});
    return std::span(pixels).subspan(indexOf(x, y, bufferWidth), static_cast<std::size_t>(width));
}

} // namespace base
