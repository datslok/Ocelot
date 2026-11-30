# Foreign content: SVG and MathML in HTML

Tree builder substep 6 (`ROADMAP.md`): `<svg>` and `<math>` in an HTML page, their elements in the SVG and MathML namespaces, their names given back the case the tokenizer lowered, and the points where HTML resumes inside them. The spec's counts are in `TREE_BUILDER.md`, "What the spec asks"; this file adds the rules' detail, two engines' code, the WPT runs waiting, and the plan. Tags: **[read]** read in the spec or source; **[inf]** inferred.

## What the spec asks

From [the tree construction dispatcher](https://html.spec.whatwg.org/multipage/parsing.html#tree-construction-dispatcher) and [the rules for parsing tokens in foreign content](https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inforeign) (§13.2.6.5) **[read]**:

- **The dispatcher:** a token goes to the current insertion mode when the stack is empty, the adjusted current node is HTML, or one of six cases holds (a MathML text integration point, mi mo mn ms mtext, with a start tag other than mglyph and malignmark or with characters; annotation-xml with `<svg>`; an HTML integration point with a start tag or characters; end of file). Otherwise to the foreign rules.
- **HTML integration points:** SVG foreignObject, desc and title, and MathML annotation-xml whose start tag had `encoding` matching `text/html` or `application/xhtml+xml` ASCII case-insensitively.
- **In body:** `<math>` and `<svg>` reconstruct the formatting elements, adjust the attributes (MathML's or SVG's, then the foreign ones), insert a foreign element in that namespace, and pop it at once when self-closing.
- **Characters:** NUL becomes U+FFFD; anything but whitespace sets frameset-ok to "not ok". Comments and processing instructions are inserted, DOCTYPEs ignored.
- **Breakout:** 44 HTML start tags, `<font>` with color, face or size, and `</br>`, `</p>` pop to a MathML text integration point, an HTML integration point or an HTML element, then go to the insertion mode.
- **Any other start tag:** in the adjusted current node's namespace, after adjusting the tag name (SVG, 37 names) and the attributes (SVG 58, MathML 1, foreign 11: `xlink:href` becomes `href` in the XLink namespace with prefix `xlink`, and so on); self-closing pops it, an SVG `<script/>` as its end tag would.
- **`</script>` in SVG:** pops it and pauses for the script; without JS, popping is all.
- **Any other end tag:** walks down the stack comparing each element's name, ASCII-lowercased, with the tag's; the first match is popped to, an HTML element hands the tag to the insertion mode.
- **The tokenizer's CDATA flag:** `<![CDATA[` opens a CDATA section only when the adjusted current node is not HTML; we already take the flag from the tree builder (`setCdataAllowed`).

## How engines do it

| Engine | Name tables | Dispatcher |
|---|---|---|
| Blink | Hash maps from the lowered name to the qualified name, built on first use from the generated SVG, MathML and XLink name lists (`AdjustSVGTagNameCase`, `AdjustSVGAttributes`, `AdjustForeignAttributes`) | `ShouldProcessTokenInForeignContent`, the spec's cases in order, then `ProcessTokenInForeignContent`, the rules nearly line for line; it also adjusts the end tag's case |
| html5ever | Matches on interned names, compiled into the parser | The spec's cases as a match |
| Ladybird | Its parser moved to Rust (`rust_html_parser_*` calls in `HTMLParser.cpp`, master, Nov 30, 2026) | |

Sources **[read]**: Chromium's `third_party/blink/renderer/core/html/parser/html_tree_builder.cc` (main, Nov 30, 2026), lines 684 to 790 and 3143 to 3290; Ladybird's `Libraries/LibWeb/HTML/Parser/HTMLParser.cpp`.

## The tests waiting

Of the 3898 WPT tree runs, 3062 pass. Of the rest, 400 are documents with `<svg>` or `<math>` (about 200 tests, each run with scripting off and on), 402 fragments (substep 7), and the rest scripted tests that need JS **[read]**, counted by a scratch script over `build/third_party/wpt-tree-tests` and the passing list.

## The plan

- **Tables by text:** sorted arrays of the spec's pairs, the lowered name to the right one, found by binary search on the tag's or attribute's text, only for elements in foreign content (6 comparisons for 58 SVG attributes). The right names are already known local names (`src/dom/known_names.txt`), so interning them costs one lookup. Over adding the 96 lowered forms to the known names for a switch on ids: names nobody else uses, for a lookup that only foreign elements make.
- **Adjusting where the element is made:** the attributes are adjusted while `createElementForToken` interns them, by the new element's namespace, which is the adjusted current node's in the foreign rules and the tag's in body; no copy of the token.
- **The dispatcher:** one namespace check per token on an HTML page; the six cases only inside SVG or MathML.
- **The CDATA flag:** set after each token from the adjusted current node, before the tokenizer reads on.
- **End tags:** the element's name text, lowered, against the tag's, inside foreign content only.
- **Staged in two pieces:** 6a, in body's `<math>` and `<svg>` with the attribute tables and the self-closing pop; 6b, the dispatcher, the integration points, the foreign rules with the tag name table, and the CDATA flag.
- **Cost:** no heap: the tables are constant data, about 3 KB. Per token on an HTML page, one comparison; per foreign element, a binary search per attribute and one for its tag. Idle: nothing.
