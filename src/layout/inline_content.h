#pragma once

#include "layout/box.h"
#include "unicode/line_breaker.h"

#include <cstdint>
#include <string>
#include <vector>

namespace layout {

// What a piece of an inline formatting context is: text, an inline box's start or end (no characters), a forced
// break (a line feed, as Chromium's), or a block inside an inline (U+FFFC, as Chromium's atomic inlines).
enum class InlineItemKind : std::uint8_t { text, openBox, closeBox, forcedBreak, block };

// A piece's box and its range of the context's string, in UTF-16 code units; a text item may be empty, all its white
// space collapsed away.
struct InlineItem {
    InlineItemKind kind = InlineItemKind::text;
    const Box* box = nullptr;
    std::uint32_t start = 0;
    std::uint32_t end = 0;
};

// An inline formatting context's content as one string (Chromium's InlineNode, docs/research/FIRST_LAYOUT.md): its
// items in tree order, white space collapsed across them, and where lines may end.
struct InlineContent {
    std::u16string text;
    std::vector<InlineItem> items;
    std::vector<unicode::BreakOpportunity> breaks;
};

/*
 * The content of a block whose children are inline, gathered once: CSS Text 3 §4.1.1's white space processing over
 * the whole context, so a space collapses with one in another element; UAX 14's breaks found once over the string,
 * those inside text-wrap-mode: nowrap dropped (§5). Phase II (spaces at a line's ends) and tabs' stops come with
 * filling lines. Cost: O(its text and boxes), without recursion.
 */
InlineContent collectInlineContent(const Box& block);

} // namespace layout
