#pragma once

#include "layout/fragment.h"
#include "layout/layout_unit.h"

namespace layout {

// A scrolling area's size from its origin at the initial containing block's top-left: how far the viewport can scroll.
struct ScrollingArea {
    LayoutUnit width;
    LayoutUnit height;
};

/*
 * The viewport's scrolling area (https://drafts.csswg.org/cssom-view/#scrolling-area, docs/research/SCROLLING.md):
 * the initial containing block united with every fragment's border box, text runs included, as CSS Overflow 3's
 * scrollable overflow counts line boxes (https://drafts.csswg.org/css-overflow-3/#scrollable), so a pre's long line
 * widens it. Only right and bottom edges: content above or left of the origin is unreachable. CSSOM View's margin
 * edges change nothing yet: the root's margins collapse with nothing (CSS 2.1 §8.3.1), so the body's bottom margin
 * lies inside the root's border box, and the root's own margin is 0 until the CSS parser. Margins and zero-area boxes
 * (which Overflow 3 leaves out) matter with positioning, whose real overflow walk is its own step. Cost: one walk over
 * the fragments a layout.
 */
ScrollingArea scrollingArea(const Fragment& viewport);

} // namespace layout
