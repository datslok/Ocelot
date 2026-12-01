#pragma once

#include "css/style_resolver.h"
#include "dom/document.h"
#include "layout/box.h"

#include <cstddef>
#include <deque>

namespace layout {

/*
 * A document's boxes (https://www.w3.org/TR/CSS2/visuren.html#box-gen, https://drafts.csswg.org/css-display-3/):
 * the viewport, the root element's box blockified, a box for each element shown and each text node, display: none
 * taking its subtree, and runs of inline content beside blocks wrapped in anonymous blocks
 * (docs/research/FIRST_LAYOUT.md). Styles are resolved as the DOM is walked, without recursion, so no depth overflows
 * the stack. Cost: a step a node shown and a box each. The document and resolver must outlive it.
 */
class BoxTree {
public:
    BoxTree(const dom::Document& document, css::StyleResolver& resolver);
    BoxTree(const BoxTree&) = delete;
    BoxTree& operator=(const BoxTree&) = delete;

    const Box& viewport() const {
        return boxes.front();
    }

private:
    friend class BoxTreeBuilder;

    // A deque, so boxes never move as more are made.
    std::deque<Box> boxes;
};

} // namespace layout
