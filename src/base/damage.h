#pragma once

#include "base/rect.h"

#include <vector>

namespace base {

// The rects of a picture changed since it was last shown, so only those are copied to the screen. Rects that overlap
// or touch merge into their bounding box; past maxRects everything becomes one box, as Firefox simplifies a region
// to a few rects (docs/architecture/base.md). Kept in the order added, never by address (rule 10).
class Damage {
public:
    // Few enough that merging stays cheap and each copy to the screen is worth its call.
    static constexpr int maxRects = 8;

    void add(Rect rect);

    bool isEmpty() const {
        return rects.empty();
    }

    // The rects so far, leaving none.
    std::vector<Rect> take();

private:
    std::vector<Rect> rects;
};

} // namespace base
