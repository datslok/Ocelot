#pragma once

#include "layout/block_stack.h"
#include "layout/box.h"
#include "layout/font_cache.h"
#include "layout/fragment.h"
#include "layout/layout_unit.h"

#include <functional>
#include <vector>

namespace layout {

// Lays a block inside an inline out at a width: its fragment and the margins from inside it, which the lines place.
using LayOutBlock = std::function<BlockResult(const Box& block, LayoutUnit containingWidth)>;

/*
 * A block of inline content's lines (https://www.w3.org/TR/CSS2/visuren.html#inline-formatting, docs/research/
 * FIRST_LAYOUT.md): its content gathered (layout/inline_content.h), each text item shaped once in its face, lines
 * filled greedily from the break opportunities, CSS Text 3 §4.1.2's spaces removed at a line's start and hung at its
 * end, a word too wide overflowing; each line as tall as its text and the block's own font (§10.8, line-height normal,
 * baselines aligned). Lines and blocks inside inlines go onto stack in order: a line ends the margins waiting above
 * it, a block inside an inline collapses its margins with those around it as a sibling block's
 * (docs/research/BLOCK_IN_INLINE.md); lines of collapsed white space alone are never made, so they are the spec's
 * phantom lines. Its text runs and blocks go into out, placed from (left, top) in the block. Cost: O(its text) to shape
 * and fill; nothing kept between layouts yet.
 */
void layoutLines(const Box& block, LayoutUnit contentWidth, LayoutUnit left, LayoutUnit top, FontCache& fonts,
                 const LayOutBlock& layOutBlock, BlockStack& stack, std::vector<Fragment>& out);

} // namespace layout
