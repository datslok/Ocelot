#include "layout/scrolling_area.h"

#include <algorithm>

namespace layout {

namespace {

// Widens area to the far edges of fragment's children, whose places are relative to the fragment at (x, y), and
// theirs, so to the depth the parser's nesting limit allows.
void uniteChildren(const Fragment& fragment, LayoutUnit x, LayoutUnit y, ScrollingArea& area) {
    for (const Fragment& child : fragment.children) {
        const LayoutUnit childX = x + child.x;
        const LayoutUnit childY = y + child.y;
        area.width = std::max(area.width, childX + child.width);
        area.height = std::max(area.height, childY + child.height);
        uniteChildren(child, childX, childY, area);
    }
}

} // namespace

ScrollingArea scrollingArea(const Fragment& viewport) {
    ScrollingArea area{.width = viewport.width, .height = viewport.height};
    uniteChildren(viewport, LayoutUnit(), LayoutUnit(), area);
    return area;
}

} // namespace layout
