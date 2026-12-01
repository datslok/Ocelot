#pragma once

#include "layout/box_tree.h"
#include "layout/fragment.h"
#include "layout/layout_unit.h"

namespace layout {

/*
 * The document's boxes laid out in a viewport of this size (https://www.w3.org/TR/CSS2/visudet.html): the viewport's
 * fragment, the root's below it. Normal flow: blocks stacked, auto widths from what margins and padding leave
 * (§10.3.3), auto heights from their content (§10.6.3), margins collapsed (§8.3.1). Lines come with substep 4: until
 * then a block of inline content is 0 px tall and its inline boxes have no fragments. Recursive, a level a box: the
 * parser's depth limit (513 open elements) bounds it. Cost: a step a block box, every time; a layout cache comes with
 * dirty layout (docs/research/FIRST_LAYOUT.md).
 */
Fragment layoutDocument(const BoxTree& tree, LayoutUnit viewportWidth, LayoutUnit viewportHeight);

} // namespace layout
