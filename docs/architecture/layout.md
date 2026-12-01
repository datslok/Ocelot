# Layout

Covers: `src/layout/`

Phase 3's first layout: the box tree now; block layout, lines and fragments with the next substeps (`ROADMAP.md`). Layer 6, above `css/` and `dom/`. The research and plan are `docs/research/FIRST_LAYOUT.md`.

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

## Printing (`layout/box_tree_printer.h`)

`printBoxTree(tree)`, what `--dump layout` writes (`docs/architecture/settings-and-commands.md`): a line a box, two spaces a level, `Viewport`, `Block <p>`, `Block (anonymous)`, `Inline <b>`, `LineBreak <br>`, `Text "..."` with `\n`, `\t`, `\"`, `\\` and other control characters as `\xHH`; names as the DOM printer's (`svg circle`). Walked without recursion. Positions and sizes join each line with block layout.

## Tests

`layout_tests.exe` (`tests/box_tree_test.cpp`): pages parsed and their trees printed against trees written by hand: hidden elements, inline content, anonymous blocks and dropped white space, pre's kept white space, a block inside an inline, br, lists, tables and SVG, escaping, the blockified root, an empty document, the styles of anonymous blocks and text. `tests/headless_test.cpp` dumps `tests/data/headless_page.html`'s boxes against `headless_page.layout.txt`, written by hand.
