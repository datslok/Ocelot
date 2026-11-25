#include "base/rect.h"

#include <algorithm>
#include <climits>

namespace base {

namespace {

int saturate(std::int64_t value) {
    return static_cast<int>(std::clamp<std::int64_t>(value, INT_MIN, INT_MAX));
}

std::int64_t right64(Rect rect) {
    return std::int64_t{rect.x} + rect.width;
}

std::int64_t bottom64(Rect rect) {
    return std::int64_t{rect.y} + rect.height;
}

// A rect from its edges, saturated: x and y are always in range, so only the size can overflow.
Rect fromEdges(int left, int top, std::int64_t right, std::int64_t bottom) {
    return Rect{.x = left, .y = top, .width = saturate(right - left), .height = saturate(bottom - top)};
}

} // namespace

int Rect::right() const {
    return saturate(right64(*this));
}

int Rect::bottom() const {
    return saturate(bottom64(*this));
}

std::int64_t area(Rect rect) {
    return rect.isEmpty() ? 0 : std::int64_t{rect.width} * rect.height;
}

Rect intersection(Rect a, Rect b) {
    const int left = std::max(a.x, b.x);
    const int top = std::max(a.y, b.y);
    const std::int64_t right = std::min(right64(a), right64(b));
    const std::int64_t bottom = std::min(bottom64(a), bottom64(b));
    if (right <= left || bottom <= top) {
        return Rect{};
    }
    return fromEdges(left, top, right, bottom);
}

Rect boundingBox(Rect a, Rect b) {
    if (a.isEmpty()) {
        return b.isEmpty() ? Rect{} : b;
    }
    if (b.isEmpty()) {
        return a;
    }
    return fromEdges(std::min(a.x, b.x), std::min(a.y, b.y), std::max(right64(a), right64(b)),
                     std::max(bottom64(a), bottom64(b)));
}

bool overlapsOrTouches(Rect a, Rect b) {
    if (a.isEmpty() || b.isEmpty()) {
        return false;
    }
    const std::int64_t left = std::max(a.x, b.x);
    const std::int64_t top = std::max(a.y, b.y);
    const std::int64_t right = std::min(right64(a), right64(b));
    const std::int64_t bottom = std::min(bottom64(a), bottom64(b));
    // Sharing an edge leaves one side at zero length; meeting at a corner leaves both.
    const bool horizontalShared = right >= left;
    const bool verticalShared = bottom >= top;
    return horizontalShared && verticalShared && (right > left || bottom > top);
}

} // namespace base
