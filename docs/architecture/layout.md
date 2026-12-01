# Layout

Covers: `src/layout/`

Phase 3's first layout: the box tree, then block layout into fragments; lines with substep 4 (`ROADMAP.md`). Layer 6, above `css/` and `dom/`. The research and plan are `docs/research/FIRST_LAYOUT.md`.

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

- **`LayoutUnit`:** 1/64 px in a saturating `int32_t`, as Blink and Ladybird: deterministic, a shift to convert, about 33.5 million px each way. `fromPixels` truncates toward zero (Blink's constructor), NaN is 0; `toString` prints it exactly (`21.4375`).
- **`Fragment`:** a box's border box placed relative to its parent fragment's, and its children; made whole by layout, no link up (Chromium's). Paint will read only fragments.

## Block layout (`layout/block_layout.h`, `layout/margin_strut.h`)

`layoutDocument(tree, width, height)` gives the viewport's fragment, the root's inside it at its margins (the initial containing block is the viewport).

- **Widths** (CSS 2.1 §10.3.3, width auto): the containing width less the margins, never below 0; the content width less the padding.
- **Heights** (§10.6.3, height auto): padding plus the stacked children; a block of inline content is 0 px tall until lines (substep 4), but counts as content.
- **Margin collapsing** (§8.3.1) bottom-up, without Chromium's BFC offset estimate, which only floats need: each block gives its parent the `MarginStrut`s (largest positive plus most negative) adjoining its top and bottom from inside, and whether it collapses through (no content and no padding between its margins). A parent adds each child's top margin and start strut to the margins waiting, places the child after their sum unless they adjoin its own top, and carries the bottom ones on; padding stops a side adjoining; the root's margins never collapse. A block collapsed through sits where it would with a bottom border, after the margins above it.
- **Cost:** recursive, a step a block box each layout, its depth bounded by the parser's 513; a cache by constraint space comes with dirty layout.

## Fonts (`layout/font_cache.h`, `app/system_font_files.h`)

- **`faceKeyFor(style)`:** the generic family, bold for a weight over 500 and italic: CSS Fonts 4's matching (§5.2 step 4) with a family's 400 and 700 faces, the system fonts' four.
- **`FontCache(source)`:** each of the 12 faces opened from a `FontFileSource` the first time it is asked for, found or not, and shared after, each with its own glyph cache id (from 1). A missing face falls back as matching would to the faces there are: the regular weight, then the upright style, then serif regular; none at all gives null. Bold and italic synthesis come later.
- **`app::SystemFontFiles`:** the source for the system's fonts, mapping each face's file (`platform::findDefaultFont`); tests give Ahem.

## Printing (`layout/box_tree_printer.h`)

`printBoxTree(tree)`, what `--dump layout` writes (`docs/architecture/settings-and-commands.md`): a line a box, two spaces a level, `Viewport`, `Block <p>`, `Block (anonymous)`, `Inline <b>`, `LineBreak <br>`, `Text "..."` with `\n`, `\t`, `\"`, `\\` and other control characters as `\xHH`; names as the DOM printer's (`svg circle`). Walked without recursion. Given the layout, each box with a fragment gets ` at (x,y) size WxH` relative to its parent's, as WebKit's dumps; inline boxes have none until lines.

## Tests

`layout_tests.exe`: `tests/box_tree_test.cpp`, pages parsed and their trees printed against trees written by hand: hidden elements, inline content, anonymous blocks and dropped white space, pre's kept white space, a block inside an inline, br, lists, tables and SVG, escaping, the blockified root, an empty document, the styles of anonymous blocks and text; `tests/block_layout_test.cpp`, `LayoutUnit`'s truncation, saturation and printing, the strut's sums, and pages laid out with every number worked out by hand: an empty body, siblings and parents collapsing, each pair of margins alone, through an empty block, padding stopping it, fractions, widths down to 0; `tests/font_cache_test.cpp`, weights to faces, each face opened once, the fallbacks in order. `tests/headless_test.cpp` dumps `tests/data/headless_page.html`'s boxes laid out at 800 × 600 against `headless_page.layout.txt`, written by hand.
