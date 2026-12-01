#pragma once

#include "layout/box.h"
#include "layout/font_cache.h"
#include "layout/fragment.h"
#include "layout/layout_unit.h"

#include <functional>
#include <vector>

namespace layout {

// What a block's lines take: their height, blocks inside inlines among them included, and whether there is any line
// or block at all (a block with none can collapse through).
struct LinesResult {
    LayoutUnit height;
    bool hasContent = false;
};

// Lays a block inside an inline out at a width: its fragment, which the lines place.
using LayOutBlock = std::function<Fragment(const Box& block, LayoutUnit containingWidth)>;

/*
 * A block of inline content's lines (https://www.w3.org/TR/CSS2/visuren.html#inline-formatting, docs/research/
 * FIRST_LAYOUT.md): its content gathered (layout/inline_content.h), each text item shaped once in its face, lines
 * filled greedily from the break opportunities, CSS Text 3 §4.1.2's spaces removed at a line's start and hung at its
 * end, a word too wide overflowing; each line as tall as its text and the block's own font (§10.8, line-height normal,
 * baselines aligned). A block inside an inline takes the lines' place between those before and after it. Its text runs
 * and blocks go into out, placed from (left, top) in the block. Cost: O(its text) to shape and fill; nothing kept
 * between layouts yet.
 */
LinesResult layoutLines(const Box& block, LayoutUnit contentWidth, LayoutUnit left, LayoutUnit top, FontCache& fonts,
                        const LayOutBlock& layOutBlock, std::vector<Fragment>& out);

} // namespace layout
