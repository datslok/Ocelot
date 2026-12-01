#pragma once

#include "layout/box.h"
#include "layout/layout_unit.h"

#include <vector>

namespace layout {

// Layout's output for one box (docs/research/FIRST_LAYOUT.md): its border box, placed relative to its parent
// fragment's border box, and its children's fragments. Made whole by layout and never changed after, with no link up,
// as Chromium's fragments: paint and hit testing read only these.
struct Fragment {
    const Box* box = nullptr;
    LayoutUnit x = {};
    LayoutUnit y = {};
    LayoutUnit width = {};
    LayoutUnit height = {};
    std::vector<Fragment> children = {};
};

} // namespace layout
