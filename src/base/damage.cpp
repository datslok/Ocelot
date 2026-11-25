#include "base/damage.h"

#include <algorithm>
#include <utility>

namespace base {

void Damage::add(Rect rect) {
    if (rect.isEmpty()) {
        return;
    }
    // Each merge grows the rect, so the ones it now reaches are looked for again until none is left.
    for (bool merged = true; merged;) {
        merged = false;
        const auto reached = std::ranges::find_if(rects, [&](Rect kept) { return overlapsOrTouches(kept, rect); });
        if (reached != rects.end()) {
            rect = boundingBox(rect, *reached);
            rects.erase(reached);
            merged = true;
        }
    }
    rects.push_back(rect);
    if (static_cast<int>(rects.size()) > maxRects) {
        Rect box;
        for (Rect kept : rects) {
            box = boundingBox(box, kept);
        }
        rects.assign(1, box);
    }
}

std::vector<Rect> Damage::take() {
    return std::exchange(rects, {});
}

} // namespace base
