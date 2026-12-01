#pragma once

#include "layout/fragment.h"
#include "layout/layout_unit.h"
#include "layout/margin_strut.h"

namespace layout {

// What laying out a block gives its parent: its fragment, which the parent places, and the margins from inside it
// that adjoin its top and its bottom (its own not among them), for the parent to collapse with its own.
struct BlockResult {
    Fragment fragment;
    MarginStrut startStrut;
    MarginStrut endStrut;
    // Its top and bottom margins adjoin (§8.3.1): no content, padding or border between them.
    bool collapsesThrough = false;
};

// Where a block's in-flow content ends: its height, and the margins adjoining its top and bottom from inside.
struct StackEnd {
    LayoutUnit height;
    MarginStrut startStrut;
    MarginStrut endStrut;
    bool collapsesThrough = false;
};

/*
 * A block's in-flow content stacked down its content box (CSS 2.1 §9.4.1) with margins collapsed (§8.3.1): child
 * blocks, whose margins collapse with each other's and, where nothing is between (topAdjoins), with the block's own;
 * and lines, which end the margins waiting above them. Block children and inline content (blocks inside inlines among
 * the lines, docs/research/BLOCK_IN_INLINE.md) both stack through it. Positions are from the content box's top.
 */
class BlockStack {
public:
    explicit BlockStack(bool topAdjoins) : topAdjoins(topAdjoins) {}

    // A child block with its own top and bottom margins: where its top border edge goes. One that collapses through
    // goes where it would with a bottom border, after the margins above it, and takes no room.
    LayoutUnit placeBlock(LayoutUnit marginTop, LayoutUnit marginBottom, const BlockResult& child);

    // A line of this height: where its top goes.
    LayoutUnit placeLine(LayoutUnit height);

    // The margins left over adjoin the block's bottom where bottomAdjoins (or, with nothing placed, its top too), else
    // end inside it.
    StackEnd finish(bool bottomAdjoins);

private:
    // Content ends the margins waiting: they adjoin the block's top when nothing is placed yet, else take their room.
    void placeWaitingMargins();

    bool topAdjoins;
    LayoutUnit y;
    MarginStrut waiting;
    MarginStrut startStrut;
    // Nothing placed yet stands between the waiting margins and the block's top.
    bool atStart = true;
};

} // namespace layout
