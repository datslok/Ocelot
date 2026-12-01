#include "layout/block_stack.h"

namespace layout {

void BlockStack::placeWaitingMargins() {
    if (atStart && topAdjoins) {
        startStrut = waiting;
    } else {
        y += waiting.sum();
    }
    atStart = false;
    waiting = {};
}

LayoutUnit BlockStack::placeBlock(LayoutUnit marginTop, LayoutUnit marginBottom, const BlockResult& child) {
    waiting.append(marginTop);
    waiting.append(child.startStrut);
    if (child.collapsesThrough) {
        const LayoutUnit top = atStart && topAdjoins ? LayoutUnit() : y + waiting.sum();
        waiting.append(marginBottom);
        waiting.append(child.endStrut);
        return top;
    }
    placeWaitingMargins();
    const LayoutUnit top = y;
    y += child.fragment.height;
    waiting.append(marginBottom);
    waiting.append(child.endStrut);
    return top;
}

LayoutUnit BlockStack::placeLine(LayoutUnit height) {
    placeWaitingMargins();
    const LayoutUnit top = y;
    y += height;
    return top;
}

StackEnd BlockStack::finish(bool bottomAdjoins) {
    if (atStart && topAdjoins) {
        return {.height = y, .startStrut = waiting, .endStrut = {}, .collapsesThrough = bottomAdjoins};
    }
    if (bottomAdjoins) {
        return {.height = y, .startStrut = startStrut, .endStrut = waiting, .collapsesThrough = false};
    }
    return {.height = y + waiting.sum(), .startStrut = startStrut, .endStrut = {}, .collapsesThrough = false};
}

} // namespace layout
