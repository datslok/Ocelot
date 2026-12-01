#pragma once

#include "css/computed_style.h"
#include "layout/layout_unit.h"

namespace layout {

// A box's margins or padding in layout units.
struct Sides {
    LayoutUnit top;
    LayoutUnit right;
    LayoutUnit bottom;
    LayoutUnit left;
};

inline Sides toUnits(const css::BoxSides& sides) {
    return {.top = LayoutUnit::fromPixels(sides.top),
            .right = LayoutUnit::fromPixels(sides.right),
            .bottom = LayoutUnit::fromPixels(sides.bottom),
            .left = LayoutUnit::fromPixels(sides.left)};
}

} // namespace layout
