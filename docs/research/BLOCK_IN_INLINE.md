# Margins of a block inside an inline

How a block inside an inline (`<span><p>a</p></span>`) collapses its margins with the blocks around it, phase 3 (`ROADMAP.md`, step 4d). Our first layout kept its margins its own, which put `headless_page.html`'s `<noscript><p>` 8 px too low and doubled the gap after it. Sources read Dec 1, 2026 in Chromium's and Servo's repositories; **[unverified]** marks what was not checked in code.

## The spec

- **The split** ([CSS 2.1 §9.2.1.1](https://www.w3.org/TR/CSS21/visuren.html#anonymous-block-level)): the inline is broken "into two boxes (even if either side is empty), one on each side of the block-level box(es)", each in an anonymous block, "the margins will be 0". The inner block becomes a sibling of those anonymous blocks.
- **Empty lines** ([§9.4.2](https://www.w3.org/TR/CSS21/visuren.html#inline-formatting)): a line box with no text, no preserved white space, no inline elements with non-zero margins, padding or borders and no other in-flow content is "treated as zero-height … and as not existing for any other purpose". [CSS Inline 3](https://drafts.csswg.org/css-inline-3/#invisible-line-boxes) calls them phantom line boxes and counts only inline-axis margins, padding and borders.
- **So** ([§8.3.1](https://www.w3.org/TR/CSS21/box.html#collapsing-margins)): the anonymous blocks around the inner block hold only phantom lines, and margins collapse through them. In `<body><noscript><p>No script</p></noscript> <p>Next</p>` with body's 8 and p's 16, the first p's top margin collapses with body's (its text at 16) and the gap between the two p's is 16.

## The engines

All give the split's answer.

- **Chromium** keeps the block in the inline formatting context, wrapped in an anonymous block, as an `InlineItem::kBlockInInline` item (`third_party/blink/renderer/core/layout/inline/`):
  - `LineBreaker::HandleBlockInInline` (`line_breaker.cc`) gives the block a line of its own, breaking before it.
  - The block is laid out with the line's constraint space, carrying the margin strut coming in; `InlineLayoutAlgorithm::PlaceBlockInInline` passes its end strut out (`end_margin_strut_ = result.EndMarginStrut()`; the wrapper "has no margins").
  - `InlineLayoutAlgorithm::Layout` resets the strut after any other line ("Margins should only collapse across 'certain zero-height line boxes'"); a block's line is exempt.
  - A line where no item creates a line box is an empty line: block size 0, the strut passed through. Collapsible white space and an inline's open and close create none, unless the inline has inline-start or inline-end border, padding or margin (`IsInlineBoxStartEmpty`, `inline_item.cc`; margin not in quirks mode). A block that collapses through leaves its line empty too.
- **Servo** (`components/layout/flow/inline/mod.rs`): `BlockLevelBox::layout_into_line_items` breaks the line before and after the block and places it with the same `PlacementState.current_margin` sibling blocks use; phantom lines add no height and leave the margin alone. `find_block_margin_collapsing_with_parent` lets the content collapse with its parent when it holds only removable white space, decoration-free inline starts and ends, and blocks that collapse with it.
- **Firefox** splits the inline (`nsCSSFrameConstructor`, "IB split"), so the margins collapse as plain siblings' **[unverified in code]**.

## WPT's tests

`css/CSS2/box-display/`: `block-in-inline-margins-collapse-with-trailing-block.html` (a 40 bottom margin inside a span and a following 30 top margin give 40), `block-in-inline-margin-collapses-with-parent-bottom.html`, `block-in-inline-margin-with-leading-text.html`, `nested-spans-with-block-in-inline-margin.html`, `block-in-inline-zero-height-margin-collapse.html`; `css/CSS2/normal-flow/`: `margin-collapse-through-block-in-inline-001.html` (an empty block inside a span, its margin once), `block-in-inline-after-block-in-inline-with-margin-collapse.html`.

## What Ocelot takes

- **Chromium's shape:** the block stays one item of the inline content; its margins and the struts from inside it collapse with the margins waiting before it, and those after it carry on out, as a sibling block's do. A line of content places the margins waiting and ends them; lines of collapsed white space are never made, so they are phantom already.
- **One stacking for both:** block layout's sibling stacking (the strut, the start and end struts, collapsing through) becomes one class that block children and inline content both feed, rather than a near-copy (CLAUDE.md rule 12).
- **Not yet:** an inline's inline-axis padding, border or margin making its empty lines real. Inline boxes draw no decorations until the CSS parser lets a page set them.
- **Cost:** unchanged, a step a box; the strut is two numbers.
