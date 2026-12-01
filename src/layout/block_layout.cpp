#include "layout/block_layout.h"

#include "layout/margin_strut.h"

#include <algorithm>
#include <utility>

namespace layout {

namespace {

struct Sides {
    LayoutUnit top;
    LayoutUnit right;
    LayoutUnit bottom;
    LayoutUnit left;
};

Sides toUnits(const css::BoxSides& sides) {
    return {.top = LayoutUnit::fromPixels(sides.top),
            .right = LayoutUnit::fromPixels(sides.right),
            .bottom = LayoutUnit::fromPixels(sides.bottom),
            .left = LayoutUnit::fromPixels(sides.left)};
}

// What laying out a block gives its parent: its fragment, which the parent places, and the margins from inside it
// that adjoin its top and its bottom (its own not among them), for the parent to collapse with its own.
struct BlockResult {
    Fragment fragment;
    MarginStrut startStrut;
    MarginStrut endStrut;
    // Its top and bottom margins adjoin (§8.3.1): no content, padding or border between them.
    bool collapsesThrough = false;
};

BlockResult layoutBlock(const Box& box, LayoutUnit containingWidth, bool isRoot);

// The block's children stacked in its content box (§9.4.1), their margins collapsed with each other and, where no
// padding is between (topAdjoins, bottomAdjoins), with the block's own (§8.3.1). Gives the content height.
LayoutUnit stackChildren(const Box& box, LayoutUnit contentWidth, const Sides& padding, bool topAdjoins,
                         bool bottomAdjoins, BlockResult& result) {
    LayoutUnit y;
    MarginStrut strut;
    // Nothing placed yet stands between the children's margins and the block's top.
    bool atStart = true;
    for (const Box* child = box.firstChild; child != nullptr; child = child->nextSibling) {
        const Sides childMargin = toUnits(child->style->box->margin);
        BlockResult childResult = layoutBlock(*child, contentWidth, false);
        strut.append(childMargin.top);
        strut.append(childResult.startStrut);
        Fragment& placed = childResult.fragment;
        placed.x = padding.left + childMargin.left;
        if (childResult.collapsesThrough) {
            // Its top border edge where it would be with a bottom border: after the margins above it.
            placed.y = padding.top + (atStart && topAdjoins ? LayoutUnit() : y + strut.sum());
            strut.append(childMargin.bottom);
            strut.append(childResult.endStrut);
            result.fragment.children.push_back(std::move(placed));
            continue;
        }
        if (atStart && topAdjoins) {
            result.startStrut = strut;
        } else {
            y += strut.sum();
        }
        atStart = false;
        placed.y = padding.top + y;
        y += placed.height;
        strut = {};
        strut.append(childMargin.bottom);
        strut.append(childResult.endStrut);
        result.fragment.children.push_back(std::move(placed));
    }
    // The margins left over adjoin the block's bottom (or, with nothing placed, its top too), else end inside it.
    if (atStart && topAdjoins) {
        result.startStrut = strut;
        result.collapsesThrough = bottomAdjoins;
    } else if (bottomAdjoins) {
        result.endStrut = strut;
    } else {
        y += strut.sum();
    }
    return y;
}

BlockResult layoutBlock(const Box& box, LayoutUnit containingWidth, bool isRoot) {
    const Sides margin = toUnits(box.style->box->margin);
    const Sides padding = toUnits(box.style->box->padding);
    BlockResult result;
    result.fragment.box = &box;
    // §10.3.3 with width auto: what the margins leave; never below 0, the right margin over-constrained then.
    result.fragment.width = std::max(LayoutUnit(), containingWidth - margin.left - margin.right);
    const LayoutUnit contentWidth = std::max(LayoutUnit(), result.fragment.width - padding.left - padding.right);
    // §8.3.1: a block's margins adjoin its children's where no padding (or border) is between; the root's never
    // collapse.
    const bool topAdjoins = !isRoot && padding.top == LayoutUnit();
    const bool bottomAdjoins = !isRoot && padding.bottom == LayoutUnit();
    LayoutUnit contentHeight;
    if (box.childrenInline) {
        // Lines come with substep 4: inline content is 0 px tall until then, but content all the same.
        result.collapsesThrough = topAdjoins && bottomAdjoins && box.firstChild == nullptr;
    } else {
        contentHeight = stackChildren(box, contentWidth, padding, topAdjoins, bottomAdjoins, result);
    }
    // §10.6.3: height auto, the content's.
    result.fragment.height = padding.top + contentHeight + padding.bottom;
    return result;
}

} // namespace

Fragment layoutDocument(const BoxTree& tree, LayoutUnit viewportWidth, LayoutUnit viewportHeight) {
    const Box& viewportBox = tree.viewport();
    Fragment viewport{.box = &viewportBox, .width = viewportWidth, .height = viewportHeight};
    const Box* root = viewportBox.firstChild;
    if (root == nullptr) {
        return viewport;
    }
    // The initial containing block is the viewport (§10.1); the root's margins collapse with nothing.
    BlockResult rootResult = layoutBlock(*root, viewportWidth, true);
    const Sides rootMargin = toUnits(root->style->box->margin);
    rootResult.fragment.x = rootMargin.left;
    rootResult.fragment.y = rootMargin.top;
    viewport.children.push_back(std::move(rootResult.fragment));
    return viewport;
}

} // namespace layout
