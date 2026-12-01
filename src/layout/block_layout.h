#pragma once

#include "layout/box_tree.h"
#include "layout/font_cache.h"
#include "layout/fragment.h"
#include "layout/layout_unit.h"

namespace layout {

/*
 * The document's boxes laid out in a viewport of this size (https://www.w3.org/TR/CSS2/visudet.html): the viewport's
 * fragment, the root's below it. Normal flow: blocks stacked, auto widths from what margins and padding leave
 * (§10.3.3), auto heights from their content (§10.6.3), margins collapsed (§8.3.1), lines of inline content
 * (layout/inline_layout.h) in the faces of fonts. Recursive, a level a box: the
 * parser's depth limit (513 open elements) bounds it. Cost: a step a block box, every time; a layout cache comes with
 * dirty layout (docs/research/FIRST_LAYOUT.md).
 */
Fragment layoutDocument(const BoxTree& tree, LayoutUnit viewportWidth, LayoutUnit viewportHeight, FontCache& fonts);

} // namespace layout
