#pragma once

#include "css/computed_style.h"
#include "dom/node.h"

#include <cstdint>

namespace layout {

// What a box is (https://drafts.csswg.org/css-display-3/#box-generation): the viewport, a block container, an inline
// box, a run of text, or a forced line break (HTML's br, `display-outside: newline`). List items and tables are
// blocks until markers and table layout (phase 4).
enum class BoxKind : std::uint8_t { viewport, block, inline_, text, lineBreak };

// A box of the box tree, layout's input (docs/research/FIRST_LAYOUT.md): owned by its BoxTree, its links owning
// nothing.
struct Box {
    BoxKind kind = BoxKind::block;
    // Its element or text node; null for the viewport and anonymous blocks.
    const dom::Node* node = nullptr;
    // A text box's is its parent element's; an anonymous block's inherits from the box around it.
    const css::ComputedStyle* style = nullptr;
    // A block's children are all inline-level (true) or all block-level (false): CSS 2.1 §9.2.1.1. A block inside an
    // inline box counts as that inline's content.
    bool childrenInline = true;
    Box* parent = nullptr;
    Box* firstChild = nullptr;
    Box* lastChild = nullptr;
    Box* nextSibling = nullptr;

    bool isBlockLevel() const {
        return kind == BoxKind::block;
    }
};

} // namespace layout
