#include "layout/block_layout.h"

#include "layout/block_stack.h"
#include "layout/box_sides.h"
#include "layout/inline_layout.h"

#include <algorithm>
#include <utility>

namespace layout {

namespace {

// Block layout's steps, sharing the page's faces.
class BlockLayout {
public:
    explicit BlockLayout(FontCache& fontCache) : fonts(fontCache) {}

    BlockResult layoutBlock(const Box& box, LayoutUnit containingWidth, bool isRoot);

private:
    void stackChildren(const Box& box, LayoutUnit contentWidth, const Sides& padding, BlockStack& stack,
                       Fragment& fragment);

    FontCache& fonts;
};

// The block's children stacked in its content box (§9.4.1), their margins collapsed (layout/block_stack.h).
void BlockLayout::stackChildren(const Box& box, LayoutUnit contentWidth, const Sides& padding, BlockStack& stack,
                                Fragment& fragment) {
    for (const Box* child = box.firstChild; child != nullptr; child = child->nextSibling) {
        const Sides childMargin = toUnits(child->style->box->margin);
        BlockResult childResult = layoutBlock(*child, contentWidth, false);
        Fragment& placed = childResult.fragment;
        placed.x = padding.left + childMargin.left;
        placed.y = padding.top + stack.placeBlock(childMargin.top, childMargin.bottom, childResult);
        fragment.children.push_back(std::move(placed));
    }
}

BlockResult BlockLayout::layoutBlock(const Box& box, LayoutUnit containingWidth, bool isRoot) {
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
    BlockStack stack(topAdjoins);
    if (box.childrenInline) {
        layoutLines(
            box, contentWidth, padding.left, padding.top, fonts,
            [this](const Box& inner, LayoutUnit width) { return layoutBlock(inner, width, false); }, stack,
            result.fragment.children);
    } else {
        stackChildren(box, contentWidth, padding, stack, result.fragment);
    }
    const StackEnd end = stack.finish(bottomAdjoins);
    result.startStrut = end.startStrut;
    result.endStrut = end.endStrut;
    result.collapsesThrough = end.collapsesThrough;
    // §10.6.3: height auto, the content's.
    result.fragment.height = padding.top + end.height + padding.bottom;
    return result;
}

} // namespace

Fragment layoutDocument(const BoxTree& tree, LayoutUnit viewportWidth, LayoutUnit viewportHeight, FontCache& fonts) {
    const Box& viewportBox = tree.viewport();
    Fragment viewport{.box = &viewportBox, .width = viewportWidth, .height = viewportHeight};
    const Box* root = viewportBox.firstChild;
    if (root == nullptr) {
        return viewport;
    }
    // The initial containing block is the viewport (§10.1); the root's margins collapse with nothing.
    BlockResult rootResult = BlockLayout(fonts).layoutBlock(*root, viewportWidth, true);
    const Sides rootMargin = toUnits(root->style->box->margin);
    rootResult.fragment.x = rootMargin.left;
    rootResult.fragment.y = rootMargin.top;
    viewport.children.push_back(std::move(rootResult.fragment));
    return viewport;
}

} // namespace layout
