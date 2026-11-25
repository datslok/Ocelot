#pragma once

#include <cstdint>
#include <format>

namespace base {

// A rectangle of whole pixels: x and y its top-left corner, y growing downward. Empty when width or height is 0 or
// less. Rects will come from page layout, which is untrusted, so edges are computed in 64 bits and saturate at the
// int range instead of wrapping.
struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool isEmpty() const {
        return width <= 0 || height <= 0;
    }

    int right() const;
    int bottom() const;

    bool operator==(const Rect&) const = default;
};

std::int64_t area(Rect rect);

// The pixels both cover; an empty rect when none.
Rect intersection(Rect a, Rect b);

// The smallest rect covering both; an empty one is left out.
Rect boundingBox(Rect a, Rect b);

// Whether the two overlap or share part of an edge, so their bounding box covers nothing either leaves out at the
// seam. Corners meeting at a single point do not count.
bool overlapsOrTouches(Rect a, Rect b);

} // namespace base

// Prints as {x, y, width x height}, so failed tests and logs show rects.
template <>
struct std::formatter<base::Rect> : std::formatter<std::string_view> {
    template <typename FormatContext>
    auto format(const base::Rect& rect, FormatContext& context) const {
        return std::format_to(context.out(), "{{{}, {}, {}x{}}}", rect.x, rect.y, rect.width, rect.height);
    }
};
