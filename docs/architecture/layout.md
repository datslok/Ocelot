# Layout

Covers: `src/layout/`

Phase 3's first layout: the box tree, then block and line layout into fragments (`ROADMAP.md`). Layer 6, above `css/` and `dom/`. The research and plan are `docs/research/FIRST_LAYOUT.md`.

## Boxes (`layout/box.h`)

- **Kinds:** viewport, block (a block container: block, list item and table displays until markers and table layout), inline box, text, and line break (HTML's br, `display-outside: newline`, by tag as its other defaults).
- **A box** holds its kind, its element or text node (null for the viewport and anonymous blocks), its style, `childrenInline`, and parent, first and last child and next sibling links that own nothing. A text box has its parent element's style.

## Building the tree (`layout/box_tree.h`)

- **`BoxTree(document, resolver)`** walks the DOM without recursion, resolving each element's style under its parent's as it goes (`docs/architecture/css.md`), so hidden subtrees cost no styles. Boxes live in a deque in the tree.
- **The root** element's box is a block whatever its display (CSS Display 3 §2.7), under the viewport; no root or a hidden one leaves the viewport alone.
- **No box** for display: none (with its subtree), comments, doctypes, processing instructions or empty text.
- **Anonymous blocks** (CSS 2.1 §9.2.1.1): when a block's children are done, if any is block-level, each run of inline-level children goes into an anonymous block with `StyleResolver::anonymousBlock`'s style; a run of text that collapses away (only spaces, tabs and line feeds under `white-space-collapse: collapse`, §9.2.2.1) makes none, its boxes left unlinked.
- **A block inside an inline** stays the inline's child, one item of its content, as Chromium, Servo and Ladybird; CSS 2.1's splitting of the inline around it (Gecko's) gives the same picture with more boxes.
- **Cost:** a step a shown node and a box each; nothing kept per hidden node.

## Units and fragments (`layout/layout_unit.h`, `layout/fragment.h`)

- **`LayoutUnit`:** 1/64 px in a saturating `int32_t`, as Blink and Ladybird: deterministic, a shift to convert, about 33.5 million px each way. `fromPixels` truncates toward zero (Blink's constructor), NaN is 0; `round` goes to the nearest pixel, halves up (Blink's `Round`), where paint snaps baselines; `toString` prints it exactly (`21.4375`).
- **`Fragment`:** a box's border box placed relative to its containing block's fragment, and its children; made whole by layout, no link up (Chromium's). Paint will read only fragments. A text run's fragment (`text` set) is one line's piece of a text box: as wide as its glyphs, as tall as its line, holding its face, size, baseline from its top, characters and glyphs (x from the run's left and y from the baseline in fractional px).

## Block layout (`layout/block_layout.h`, `layout/block_stack.h`, `layout/margin_strut.h`)

`layoutDocument(tree, width, height)` gives the viewport's fragment, the root's inside it at its margins (the initial containing block is the viewport).

- **Widths** (CSS 2.1 §10.3.3, width auto): the containing width less the margins, never below 0; the content width less the padding.
- **Heights** (§10.6.3, height auto): padding plus the stacked children, or its lines; a block of inline content with no line, and no block in it that does not collapse through, collapses through.
- **Margin collapsing** (§8.3.1) bottom-up, without Chromium's BFC offset estimate, which only floats need: each block gives its parent the `MarginStrut`s (largest positive plus most negative) adjoining its top and bottom from inside, and whether it collapses through (no content and no padding between its margins). A parent adds each child's top margin and start strut to the margins waiting, places the child after their sum unless they adjoin its own top, and carries the bottom ones on; padding stops a side adjoining; the root's margins never collapse. A block collapsed through sits where it would with a bottom border, after the margins above it. `BlockStack` does this stacking for both kinds of content: `placeBlock` for a child block or a block inside an inline, `placeLine` for a line, which ends the margins waiting above it, and `finish` giving the height and the struts.
- **Cost:** recursive, a step a block box each layout, its depth bounded by the parser's 513; a cache by constraint space comes with dirty layout.

## Lines (`layout/inline_layout.h`)

`layoutLines(block, width, left, top, fonts, layOutBlock, stack, out)` lays a block of inline content out onto the block's `BlockStack`; `BlockLayout` (block layout's steps, holding the font cache) calls it and lays out the blocks inside inlines for it.

- **Shaping:** each text item once in its face (`FontCache`, `faceKeyFor`), its glyphs' advances summed into each character's width (a cluster's on its first character), prefix sums making any range's width a subtraction. Per item, not across items of one font as Chromium: no kerning between elements.
- **Filling** (CSS's default `text-wrap: wrap`): the text between blocks inside inlines, greedily: each break opportunity taken while the line's content up to it fits, a word too wide overflowing alone; the segment's end a forced break. Phase II (CSS Text 3 §4.1.2): collapsible spaces at a line's start removed, at its end hanging (out of its width and runs); a forced break's line feed takes no width. A line's width counts its tab stops (`lineWidth`).
- **Lines** (CSS 2.1 §9.4.2, §10.8): one of collapsed spaces alone is as if it did not exist, one ending in a forced break exists even empty. Its extent above and below the baseline is the largest of the block's strut (its own font) and its text items', each `line-height: normal`: the font's line height, its leading split with the half above floored (Blink). Baselines aligned only; an empty inline box's font does not count yet.
- **Tab stops** (CSS Text 3 §4.1.2, `docs/research/TAB_STOPS.md`): a preserved tab shifts the next glyph to the next stop, multiples of its `tab-size` times the block's space advance from the line's start (the content edge, until `text-indent` and floats), the one after when nearer than 0.5ch of the block's font (Ladybird's, over Chromium's half a space); each tab of a run takes a stop; a tab size of 0 renders none. A tab draws no glyph. The block's tabs are listed once and its space and `0` shaped only when it has some; a line's width walks the prefix sums between its tabs, so a line costs O(its tabs).
- **Runs:** a text item's piece on a line, placed after the line's text before it (tab stops counted), at the line's top; its glyphs placed by a pen from the line's start.
- **Blocks inside inlines** end the lines before them; laid out at the full width and placed on the stack as a sibling block, so their margins collapse with those around them through the lines of nothing beside them, which are never made, as Chromium's (`docs/research/BLOCK_IN_INLINE.md`). An inline's inline-axis padding, border or margin making those lines real waits for inline decorations.

## Inline content (`layout/inline_content.h`)

`collectInlineContent(block)` gathers a block of inline children once, as Chromium's CollectInlines: one UTF-16 string and items in tree order, without recursion.

- **Items:** text (its range, possibly empty once collapsed), an inline box's open and close (no characters), a forced break (br, a line feed), a block inside an inline (U+FFFC, as Chromium's atomic inlines).
- **White space** (CSS Text 3 §4.1.1) over the whole context in one pass: under `collapse`, any run of spaces, tabs and segment breaks is one space, a space after a collapsible space dropped even in another element (rules 1 to 4); opening or closing a box leaves that alone, text, a br or a block ends it. Under `preserve` the text is kept as it is, its spaces not collapsible. §4.1.3's removal of a break beside a zero-width space or between East Asian wide characters waits for East Asian Width data. Phase II, at a line's ends, comes with filling lines.
- **Breaks:** UAX 14's, from the line breaker run once over the string; a soft one whose preceding character's item is `text-wrap-mode: nowrap` is dropped (CSS Text 3 §5, the character before deciding, as Chromium's). A preserved line feed is a mandatory break.

## Fonts (`layout/font_cache.h`, `app/system_font_files.h`)

- **`faceKeyFor(style)`:** the generic family, bold for a weight over 500 and italic: CSS Fonts 4's matching (§5.2 step 4) with a family's 400 and 700 faces, the system fonts' four.
- **`FontCache(source)`:** each of the 12 faces opened from a `FontFileSource` the first time it is asked for, found or not, and shared after, each with its own glyph cache id (from 1). A missing face falls back as matching would to the faces there are: the regular weight, then the upright style, then serif regular; none at all gives null. Bold and italic synthesis come later. `faceWithId(id)` finds an opened face again by its id, as a display list names it; null for an id no opened face has.
- **`app::SystemFontFiles`:** the source for the system's fonts, mapping each face's file (`platform::findDefaultFont`); tests give Ahem.

## Scrolling area (`layout/scrolling_area.h`)

`scrollingArea(viewport)`: how far the viewport scrolls, from the initial containing block's origin (CSSOM View's scrolling area, `docs/research/SCROLLING.md`): the ICB united with every fragment's border box, text runs included, as Overflow 3 counts line boxes, so a pre's long line widens it. Right and bottom edges only, as content above or left of the origin is unreachable. Margins change nothing yet: the root's collapse with nothing, so the body's bottom margin lies inside the root's border box, and the root's own is 0 until the CSS parser; positioning will need a real overflow walk. One recursive walk a layout, as deep as the parser's nesting limit.

## Printing (`layout/box_tree_printer.h`)

`printBoxTree(tree)`, what `--dump layout` writes (`docs/architecture/settings-and-commands.md`): a line a box, two spaces a level, `Viewport`, `Block <p>`, `Block (anonymous)`, `Inline <b>`, `LineBreak <br>`, `Text "..."` with `\n`, `\t`, `\"`, `\\` and other control characters as `\xHH`; names as the DOM printer's (`svg circle`). Walked without recursion. Given the layout, each box with a fragment gets ` at (x,y) size WxH` relative to its containing block's, as WebKit's dumps, and a text box each run on a line below it, `text run at (x,y) width W: "text"`; inline boxes have none.

## Tests

`layout_tests.exe`: `tests/box_tree_test.cpp`, pages parsed and their trees printed against trees written by hand: hidden elements, inline content, anonymous blocks and dropped white space, pre's kept white space, a block inside an inline, br, lists, tables and SVG, escaping, the blockified root, an empty document, the styles of anonymous blocks and text; `tests/block_layout_test.cpp`, `LayoutUnit`'s truncation, saturation and printing, the strut's sums, and pages laid out with every number worked out by hand: an empty body, siblings and parents collapsing, each pair of margins alone, through an empty block, padding stopping it, fractions, widths down to 0; `tests/font_cache_test.cpp`, weights to faces, each face opened once, the fallbacks in order, faces by id; `tests/inline_layout_test.cpp` and `text_run_test.cpp`, lines and margins worked out by hand in Ahem (`tests/ahem_font_files.h`, every glyph 1 em; `tests/laid_out_page.h` lays a page out, `tests/layout_dump.h` prints it; both shared with the paint tests through `layout_test_support`): greedy filling, hanging and removed spaces, overflow, br, line heights from fonts, empty lines, pre, blocks inside inlines and their margins collapsing with the blocks around them, with the parent's bottom, with each other, through an empty one and inside nested inlines, nowrap, runs per line, each glyph's place; `tests/tab_stop_test.cpp`, in Ahem's 13 px pre: a tab to the next stop with no glyph, a stop each for a run of tabs and one at a stop, 0.5ch, across elements and lines, the block's space over the tab's font, 4 in a source page (`test::Source`); `tests/inline_content_test.cpp`, each page's string, items and breaks: boxes, spaces collapsed across elements, segment breaks and tabs, the edges kept, pre, br, a block inside an inline, nowrap, emptied text; `tests/scrolling_area_test.cpp`, sizes worked out by hand: at least the viewport, the root's bottom, a pre's long line, a run placed by its ancestors. `tests/headless_test.cpp` dumps `tests/data/headless_page.html`'s boxes laid out at 800 × 600 in Ahem (`dumpPage` takes a font source) against `headless_page.layout.txt`, written by hand.
