# The page on screen: default styles, the first layout, paint

Phase 3's first step puts a saved page's DOM on screen before the CSS parser exists: styled by the spec's default rules only, laid out in normal flow (blocks and lines), painted into a display list and drawn on the CPU. Then each CSS step visibly changes the page. How shipped engines style by default, store computed style, build boxes, lay out blocks and lines, paint and scroll. Sources fetched unless marked [memory]; Ladybird has moved its layout and painting to Rust (`Libraries/LibWeb/Rust/src/`), so its links are the Rust files.

## The default style sheet

- **The spec's rules** (HTML §15.3, [rendering](https://html.spec.whatwg.org/multipage/rendering.html)): `display: none` for `area, base, basefont, datalist, head, link, meta, noembed, noframes, param, rp, script, style, template, title` and `[hidden]`; `html, body { display: block }`; `p, pre, blockquote, figure, listing, plaintext, xmp { margin-block: 1em }`; `pre, listing, plaintext, xmp { font-family: monospace; white-space: pre }`; `em, i, cite, dfn, var { font-style: italic }`; `b, strong { font-weight: bolder }`; `code, kbd, samp, tt { font-family: monospace }`; lists `margin-block: 1em`, `padding-inline-start: 40px`.
- **Body's 8 px** is no rule in the spec (it comes from `marginwidth`/`marginheight`'s default); every engine writes `body { margin: 8px }` (Blink `html.css`, Ladybird `Default.css` line 15).
- **Headings** (`:heading { font-weight: bold }`):

| Level | margin-block | font-size |
|---|---|---|
| 1 | 0.67em | 2em |
| 2 | 0.83em | 1.5em |
| 3 | 1em | 1.17em |
| 4 | 1.33em | 1em |
| 5 | 1.67em | 0.83em |
| 6 | 2.33em | 0.67em |

- **`h1` inside `article`, `aside`, `nav`, `section`** no longer shrinks: gone from the spec and from Firefox (138), WebKit and Ladybird; Chrome only warns ([MDN](https://developer.mozilla.org/en-US/blog/h1-element-styles/)).
- **Quirks mode:** `form { margin-block-end: 1em }`, `li` markers inside, tables resetting inherited fonts, and §15.3.9's rule that a first or last child's default margin collapses to 0 inside `body`, `td`, `th` (Blink and WebKit's private `__qem` unit).

| Engine | Sheets | Lines / bytes |
|---|---|---|
| Blink | `html.css`, `quirks.css` | 2,867 / 91,140; 77 / 2,588 |
| Firefox | `html.css`, `ua.css`, `quirk.css` | 1,202 / 25,781; 560 / 14,127; 104 / 3,157 |
| WebKit | `html.css`, `quirks.css` | 1,639 / 55,322; 78 / 2,283 |
| Ladybird | `Default.css`, `QuirksMode.css` | 2,402 / 97,559 (1,017 lines are 178 `@counter-style`s); 53 / 1,200 |
| Servo | `user-agent.css`, `servo.css`, `presentational-hints.css`, `quirks-mode.css` | 495 / 12,920; 578 / 12,530; 279 / 9,196; 52 / 1,457 |

- **Blink** stores the sheet compressed, parses it once a renderer process "and intentionally leaked" into shared `RuleSet`s; SVG, MathML and fullscreen sheets only on first use ([css_default_style_sheets.cc](https://chromium.googlesource.com/chromium/src/+/refs/heads/main/third_party/blink/renderer/core/css/css_default_style_sheets.cc)). **Ladybird** embeds `Default.css` as a C++ string at build time and parses it like any sheet ([Default.css](https://github.com/LadybirdBrowser/ladybird/blob/master/Libraries/LibWeb/CSS/Default.css)). Firefox shares its parsed sheets across processes [memory].
- **Without a parser:** robinson has no default sheet nor inheritance ([toy engine part 4](https://limpet.net/mbrubeck/2014/08/23/toy-layout-engine-4-style.html)); Dillo (55 lines, `body { margin: 5px }`, [styleengine.cc](https://github.com/dillo-browser/dillo/blob/master/src/styleengine.cc)) and litehtml (638 lines, [master_css.h](https://github.com/litehtml/litehtml/blob/master/include/litehtml/master_css.h)) keep a sheet as a string and parse it. No shipped engine with a cascade keeps a lasting C++ "tag to style" table; only pre-CSS browsers styled tags in code.

## Computed style

- **Initial values and inheritance** ([css-fonts-4](https://drafts.csswg.org/css-fonts-4/), [css-color-4](https://drafts.csswg.org/css-color-4/#the-color-property)): `display: inline`, margins and padding 0, `background-color: transparent` (none inherited); `font-family` the browser's, `font-size: medium` (computed to px, `em` and % of the parent's), `font-weight: 400`, `font-style: normal`, `color: CanvasText`, `white-space: normal`, `line-height: normal`, `text-align: start` (all inherited). `white-space` is now a shorthand of `white-space-collapse` and `text-wrap-mode` [memory].
- **`bolder`** of the parent's weight w: below 350 → 400, below 550 → 700, below 900 → 900, else w. Size keywords: xx-small 3/5 … medium 1, large 6/5, x-large 3/2, xx-large 2, xxx-large 3.
- **Blink** generates `ComputedStyle` from `css_properties.json5`: 353 properties in field groups, 210 grouped by how often pages use them (`css_properties_ranking.json5`) so rare ones sit in sub-structs allocated on first use; groups shared and copied on write. No sibling style-sharing cache any more; a `MatchedPropertiesCache` reuses groups for elements that matched the same declarations ([css_properties.json5](https://chromium.googlesource.com/chromium/src/+/refs/heads/main/third_party/blink/renderer/core/css/css_properties.json5)).
- **Stylo** (Firefox): 23 style structs, 7 inherited (Font, List, Text, Visibility, UI, TableBorder, SVG) and 16 reset ([nsStyleStructList.h](https://github.com/mozilla-firefox/firefox/blob/main/layout/style/nsStyleStructList.h)); `ComputedValues` is 248 bytes of pointers to shared structs ("large pages generate tens of thousands"); an unchanged struct is the parent's pointer (inherited) or the default's (reset) ([Quantum CSS](https://hacks.mozilla.org/2017/08/inside-a-super-fast-css-engine-quantum-css-aka-stylo/)). A sharing cache of 32 candidates shares a whole style between cousins with the same parent style, id, classes and attributes. No published hit rates.
- **Ladybird** splits `ComputedValues` the same way: 5 inherited groups, 17 non-inherited ([ComputedValues.h](https://github.com/LadybirdBrowser/ladybird/blob/master/Libraries/LibWeb/CSS/ComputedValues.h)).
- **So** RAM grows with the number of distinct groups, not elements: a pointer or two an element. A plain page has a handful (body, p, h1–h6, a, li).

## Fonts on Windows

- **Chrome and Edge:** Times New Roman for standard and serif, Arial for sans-serif, Consolas for monospace when ClearType is on (else Courier New); 16 px default, 13 px fixed ([locale_settings_win.grd](https://chromium.googlesource.com/chromium/src/+/refs/heads/main/chrome/app/resources/locale_settings_win.grd), `prefs_tab_helper.cc`).
- **Firefox:** `font.name-list.serif.x-western` Times New Roman, sans-serif Arial, monospace Consolas, default serif; `font.size.variable.x-western` 16, `font.size.monospace.x-western` 13 ([all.js](https://github.com/mozilla-firefox/firefox/blob/main/modules/libpref/init/all.js)).
- **13 px monospace:** when the family is the generic `monospace` and the size is still the default, Blink and Gecko use the fixed size, so `pre` and `code` show at 13 px [memory].
- **On this machine:** `times.ttf`, `timesbd.ttf`, `timesi.ttf`, `timesbi.ttf`, `arial*.ttf`, `consola.ttf`, `consolab.ttf`, `consolai.ttf`, `consolaz.ttf`: one file a weight and style, so bold and italic need no synthesis.

## Boxes

- **CSS 2.1 §9.2.1.1** ([visuren](https://www.w3.org/TR/CSS2/visuren.html)): a block container's in-flow children are all block-level or all inline-level, runs of inlines wrapped in anonymous blocks; an inline holding a block "is broken around" it. §9.2.2.1: white space that collapses away makes no box. `display: none` makes no box for the subtree; `display: contents` none for itself, its children taking its place [memory].
- **Gecko** follows the split literally ("{ib} split", `nsCSSFrameConstructor::ConstructInline`): one element becomes several frames linked as continuations, kept by 5 invariants ([nsCSSFrameConstructor.cpp](https://raw.githubusercontent.com/mozilla/gecko-dev/master/layout/base/nsCSSFrameConstructor.cpp)).
- **Chromium, Servo and Ladybird no longer split:** a block inside an inline stays in the inline formatting context as one item (Chromium `IsBlockInInline()`, [layout_object.h](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/core/layout/layout_object.h); Servo `InlineItem::BlockLevel`, [inline/mod.rs](https://raw.githubusercontent.com/servo/servo/main/components/layout/flow/inline/mod.rs); Ladybird's `child_list.rs` keeps inline and block counts a parent so its questions take constant time). Its margins collapse as the split's would: `BLOCK_IN_INLINE.md`.
- **Input and output apart** ([layout_ng.md](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/core/layout/layout_ng.md)): a layout reads only (box, its style and children, a constraint space, a break token) and returns an immutable fragment tree, positions relative to the parent, no up links; paint and hit testing read fragments only. Legacy layout mixed both on mutable objects: patched with `ForceLayout()`, a "growing rectangle" bug through Chrome 92, one flex chain of "approximately 10 bugs over … more than a year" ([LayoutNG](https://developer.chrome.com/docs/chromium/layoutng)). Reuse rebuilds only the spine ([data structures](https://developer.chrome.com/docs/chromium/renderingng-data-structures)). Servo: box tree, then fragment tree.

## Blocks

- **Widths** (CSS 2.1 §10.3.3): margins + borders + padding + width = the containing block's width, `auto` solving it, an over-constrained case ignoring margin-right (LTR). **Auto height** (§10.6.3): to the last in-flow child's bottom margin edge after collapsing [memory].
- **Margin collapsing** (§8.3.1) as `max(positive) + min(negative)`: `max(3, 7, 11) + min(−5, −13) = −2`. Chromium's `MarginStrut` (a positive and a negative) goes in with a BFC offset estimate and only the end strut comes out, avoiding the circular dependency of bubbling both up; border or padding at the start resolves it; empty blocks collapse through ([block_layout.md](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/core/layout/block_layout.md)).
- **Normal flow without floats needs:** §10.3.3 widths with auto margins, auto heights, collapsing between siblings, parent and first or last child (no border, padding or clearance between) and through empty blocks; the root stops collapsing.

## Lines

- **Chromium** ([inline README](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/core/layout/inline/README.md)): CollectInlines walks the formatting context once into one string, collapsing white space as it goes (atomic inlines as U+FFFC), with items (start, end, shape result, box, type) cut at style, direction and script; the longest runs of one style shaped together; `LineBreaker` fills lines from items; lines go out as one flat `FragmentItems` list per context, `(item, descendant count)` in tree order, box fragments only for boxes that paint. A separate `NeedsCollectInlines` bit.
- **Servo** the same: `InlineFormattingContext { inline_items, inline_boxes, text_content }`, start and end markers for inline boxes in a flat array. **Gecko** builds text runs across frames 200 lines at a time ([nsTextFrame.cpp](https://raw.githubusercontent.com/mozilla/gecko-dev/master/layout/generic/nsTextFrame.cpp)).
- **White space** (CSS Text 3 §4.1, [css-text-3](https://www.w3.org/TR/css-text-3/)): phase I collapses a space after a space "even one outside the boundary of the inline … within the same inline formatting context", so the whole context's string is collapsed at once; `pre` keeps everything and breaks only at newlines. Phase II as in [PARAGRAPH.md](PARAGRAPH.md).

## Dirty layout and units

- **Dirty bits:** Chromium `NeedsLayout()` = self, child or simplified; `SetChildNeedsLayout` marks the chain up. Gecko `NS_FRAME_IS_DIRTY`, `NS_FRAME_HAS_DIRTY_CHILDREN` ([nsFrameStateBits.h](https://raw.githubusercontent.com/mozilla/gecko-dev/master/layout/generic/nsFrameStateBits.h)), lines dirtied one by one.
- **LayoutNG's cache:** each box keeps its last constraint space and result; a clean box with an equal space is a hit; a fixed-width box ignores a new available width; a box can move without relayout unless its incoming margin strut changed. On a window resize every auto-width block misses: lines refill, shaping does not rerun. No published speed numbers ("similar or slightly better", [chromium.org](https://www.chromium.org/blink/layoutng/)).
- **Fixed point:** Blink `LayoutUnit` and Ladybird `CSSPixels` are 1/64 px in a saturating `int32`; Gecko 1/60 px ([AppUnits.h](https://raw.githubusercontent.com/mozilla/gecko-dev/master/gfx/src/AppUnits.h)). WebKit moved from 1/60 to 1/64 in 2012 to convert to floats without loss and without division; position and size snap together at paint ([LayoutUnit](https://trac.webkit.org/wiki/LayoutUnit)).
- **Memory:** no published sizes; estimates from size asserts: 60–90 B a Blink `LayoutObject`, 50–70 B a fragment item.

## Painting

- **Order** (CSS 2.1 Appendix E, [zindex](https://www.w3.org/TR/CSS2/zindex.html)): step 4, block descendants' backgrounds then borders in tree order; step 5 floats; step 7, each line box's inline boxes (background, border, then underline, overline, text, line-through); outlines last. Chromium paints each layer in phases over its objects: block backgrounds, floats, foreground, outlines ([paint_phase.h](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/core/paint/paint_phase.h)); Ladybird likewise.
- **Display lists:** Chromium's items carry a client id and a visual rect, kept across frames and copied when their object did not change ([platform paint README](https://chromium.googlesource.com/chromium/src/+/main/third_party/blink/renderer/platform/graphics/paint/README.md)); `cc::PaintOpBuffer` packs ops into one byte buffer, 8-byte aligned, and an R-tree (6–11 children a node) finds the ops a rect needs in paint order ([rtree.h](https://chromium.googlesource.com/chromium/src/+/main/cc/base/rtree.h)). Ladybird's commands are plain structs in a byte buffer, `FillRect` about 32 B and `DrawGlyphRun` about 72 B plus 12 B a glyph (float positions).
- **Retained lists:** Firefox rebuilt its list every paint, over 40% of paint time; retaining it cut paints of 16 ms or more by almost 30% ([retained display lists](https://mozillagfx.wordpress.com/2018/01/09/retained-display-lists/)).
- **Raster:** Chromium tiles 256 × 256, WebRender and Ladybird 1024 × 512, each re-rastering only what changed.
- **Scrolling before compositors:** Gecko blitted and painted the exposed strip, but not when more than half the window needed repainting ([bug 442291](https://bugzilla.mozilla.org/show_bug.cgi?id=442291)); blitting on screen then painting was not atomic, fixed by scrolling inside a kept back buffer ([bug 532544](https://bugzilla.mozilla.org/show_bug.cgi?id=532544)). Scroll positions are doubles, painted snapped to device pixels. At 1920 × 1080 a frame is 8.3 MB; a 40 px wheel step exposes 3.7% of it.

## Dumps and reference tests

- **WPT reftests** ([reftests](https://web-platform-tests.org/writing-tests/reftests.html)): `<link rel=match>` or `mismatch`, 800 × 600, `<meta name=fuzzy content="maxDifference=15;totalPixels=300">`. Chromium's pixel tests are 800 × 600 too and prefer reference pages to saved PNGs ([writing_web_tests.md](https://chromium.googlesource.com/chromium/src/+/main/docs/testing/writing_web_tests.md)); Firefox's are 800 × 1000.
- **Layout dumps:** WebKit's render tree (`RenderBody {BODY} at (8,8) size 784x584`, `text run at (2,2) width 96: "…"`, positions relative to the parent); Ladybird's (`frag 0 from TextNode start: 0, length: 3, rect: [8,8 27.15625x16] baseline: 13`), rebaselined by a command ([Testing.md](https://github.com/LadybirdBrowser/ladybird/blob/master/Documentation/Testing.md)).

## The options for styling before the parser

- **A. A C++ function, tag to computed values.** Fast to write, but inheritance, `em` and quirks tangle into tag code, and it copies the spec's sheet as code (rules 4, 12); a larger rewrite later.
- **B. The CSS parser first.** Nothing thrown away, but weeks of nothing new on screen.
- **C. The spec's rules as data, matched by tag name** (recommended): a table of {tags, declarations} in §15.3's order with section links, applied by the same cascade order and inheritance the real one uses. Later only the table (about 200 lines) goes, for the real sheet embedded as text and parsed once a process (Ladybird, Blink); computed style, inheritance and `em` resolution stay.

## What Ocelot takes

- **Style:** option C. A computed style of shared, immutable groups, inherited apart from non-inherited, an element pointing to its own or its parent's; `em`, `bolder` and keywords resolved to px; the 13 px monospace rule; quirks margins later with quirks pages. Serif Times New Roman 16 px, monospace Consolas 13 px, black on white (our canvas colours, [COLOR_SCHEME.md](COLOR_SCHEME.md)). Font matching (CSS Fonts §5) is its own later step: for now family plus bold and italic pick a file.
- **Boxes:** a box tree from the DOM and styles: no box for `display: none`, anonymous blocks around inline runs, a block inside an inline as one item (Chromium, Servo, Ladybird; a comment says why it differs from §9.2.1.1's split).
- **Layout as a function:** (box, constraint space: available width, margin strut, BFC offset estimate) → (immutable fragment, end strut), reading nothing else, so the cache later is correct by construction. Units 1/64 px in a saturating `int32`, deterministic on every machine (rule 10).
- **Lines:** each inline formatting context collected once into one UTF-16 string with items, white space collapsed over the whole string, our line breaker run once on it, the longest runs of one font shaped once each (`text::Paragraph` grows into this: today it is one font); lines filled greedily from cached advances, so a new width never reshapes; lines as one flat fragment list a context. Baseline alignment only; line height as PARAGRAPH.md.
- **Paint:** Appendix E's phases (block backgrounds, then lines' text), into a display list of plain commands in one buffer (`FillRect`, `GlyphRun` with its glyphs in a side buffer, no pointers, so it can later cross a process as a message, rule 9), recorded once in page coordinates so scrolling never re-records. A list sorted by top edge finds the items a rect needs (an R-tree when positioning arrives).
- **Raster and scrolling:** only damaged rects, cleared then replayed from the list; a scroll moves the kept buffer's rows and paints the exposed strip, a full repaint past half the window (Gecko's rule).
- **Opening a page:** `ocelot.exe <file>` shows a saved page in the window, read as `--headless` reads it; with no file the canvas shows empty. Phase 1's paragraph view goes.
- **Costs:** styling O(elements); RAM a pointer or two an element plus a few shared groups. Layout O(boxes + glyphs) at first; a resize refills lines, never reshapes. Display list as Ladybird's sizes above. Idle nothing. A scroll: one copy of the window (about 1 ms at 1080p [memory]) plus the strip's items, not the page's length. Dirty bits and the layout cache, so a change costs what changed, come as their own step once a page can change (the CSS steps' live reload, later JS).

## The plan, in substeps (each testable, each visible from d on)

- **a. Computed style:** the groups, initial values, inheritance, the §15.3 table by tag name, `em` and keywords; tests: `h1`'s 32 px bold and 21.44 px margins, `pre` at 13 px Consolas.
- **b. The box tree and `--dump layout`:** boxes, anonymous blocks, block-in-inline; the dump in WebKit's shape (`at (x,y) size w×h`, relative to the parent); tests: trees written by hand from the spec.
- **c. Block layout:** widths, auto heights, margin collapsing, 1/64 px units; tests through `--dump layout` at 800 × 600.
- **d. Lines:** collecting, collapsing, shaping by font run, filling, baselines; then painting into the display list and the window: `ocelot.exe page.html` shows the page. First visible result.
- **e. `--dump png` and reference pages:** 800 × 600, compared with a saved picture, fuzzy as WPT's meta.
- **f. Scrolling:** the wheel and keys, blit plus the strip.
