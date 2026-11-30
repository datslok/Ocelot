# Fragment parsing and the depth limit

Tree builder substep 7 (`ROADMAP.md`): parsing markup as the children of a context element, as `innerHTML` will, and Blink's limit of 512 nested elements. `TREE_BUILDER.md` holds the first look at both ("What the spec requires", "How shipped engines do it", the depth limit pick); this file adds the spec's current algorithm, five engines' code, the open spec issue on depth, and the plan. Tags: **[read]** read in the spec or source; **[inf]** inferred.

Sources, read Nov 30, 2026 **[read]**: the spec's [parsing chapter](https://html.spec.whatwg.org/multipage/parsing.html#parsing-html-fragments) (§13.4); the engines at `main` (Ladybird `master`): Blink's `third_party/blink/renderer/core/html/parser/` (`html_tree_builder.cc`, `html_construction_site.cc`, `html_document_parser.cc`, `html_stack_item.h`, `html_document_parser_fastpath.cc`), WebKit's `Source/WebCore/html/parser/` (`HTMLTreeBuilder.cpp`, `HTMLConstructionSite.cpp`, `HTMLElementStack.cpp`), Firefox's `parser/html/` (`nsHtml5StringParser.cpp`, `nsHtml5TreeBuilderCppSupplement.h`, `javasrc/TreeBuilder.java`, `nsHtml5FragmentFastPath.cpp`), Ladybird's `Libraries/LibWeb/HTML/Parser/` (`HTMLParser.cpp`, `Rust/src/parser.rs`, `fragment.rs`), html5ever's `html5ever/src/` (`tree_builder/mod.rs`, `driver.rs`); [whatwg/html#3732](https://github.com/whatwg/html/issues/3732) on nesting depth.

## What the spec asks

[Initialize an HTML fragment parser](https://html.spec.whatwg.org/multipage/parsing.html#parsing-html-fragments) and the fragment parsing algorithm, without the sanitizer, shadow roots and scripts **[read]**:

- **Two documents:** a new temporary Document, in quirks or limited-quirks mode when the context's document is; the returned DocumentFragment belongs to the target's own document.
- **The tokenizer's state from the context:** title, textarea RCDATA; style, xmp, iframe, noembed, noframes RAWTEXT; script script data; noscript RAWTEXT only with scripting; plaintext PLAINTEXT; any other element data.
- **A lone root:** an `html` element appended to the temporary document, the only element on the stack of open elements; "in template" pushed for a template context.
- **The redirection map:** the parser's insertion target redirection map gets root → (fragment, null). The "adjusted insertion location" looks up each insertion's parent in the map, so everything aimed at the root lands in the fragment, and the root stays empty. The map has 14 uses; all but this one are the sanitizer's "replace with children" and shadow roots.
- **The context as a start tag:** a fake start tag with the context's name and attributes, used for the integration point checks (annotation-xml's `encoding`).
- **Reset the insertion mode**, which uses the context in place of the root (step 3); the form element pointer is the nearest form at or above the context.
- **The fragment cases elsewhere:** 36 spots marked "(fragment case)". The ones left in our code: the adjusted current node (the context while the stack holds only the root), reset's steps 3, 13 and 14.1, in body's `<input>` and `<select>` in a select context, `</html>` in after body, `</frameset>` at the root, and the end tags in caption, row and table body that find nothing in scope.
- **Scripts:** a fragment's `<script>` is marked already started, as all of ours are without JS.

The redirection map is new: the older spec parsed under the root, then moved the root's children into the fragment.

## How engines do it

| | Blink | WebKit | Firefox | Ladybird | html5ever |
|---|---|---|---|---|---|
| Where nodes go | The fragment is the stack's root, no `html` element ("for efficiency, we skip step 4.2") | As Blink | The target itself is the stack's root; `innerHTML` appends straight into the element | A detached `html` root, a "sentinel … whose root insertions are redirected to the output fragment" | Under an `html` root, as the older spec; the embedder moves them |
| Redirection map | No; the sanitizer keeps a location per stack item | No | No | **Yes**, a hash map with the spec's 14 uses | No |
| Temporary document | No | No | No | No, without a sanitizer | The embedder's |
| Context | The real element, its attributes copied for annotation-xml | The real element, `encoding` read off it | A name and namespace: the root's stack entry pretends to be the context's kind, annotation-xml never an integration point ("Blink does not check the encoding attribute… let's do the same") | The real element, attributes passed in | A real or fake element |
| Tokenizer state | PLAINTEXT for every raw text context (no errors reported, so the same) | As the spec, HTML contexts only | As the spec; SVG and MathML contexts data | As the spec | As the spec |

- **Fast paths** **[read]**: Blink, WebKit, Firefox and Ladybird each try a simple parser first for `innerHTML`, giving up on anything unusual (misnesting, `on*` attributes, a form ancestor, most character references) and at depth 512 (Firefox 128, Ladybird 128). Blink records parse time as "typically < 1ms (even at the 99%)". WebKit also reuses the last `innerHTML`'s tree when the new text starts the same. None gives a speedup figure.
- **Form pointer and quirks** **[read]**: all five as the spec, from the context's ancestors and document.

## The depth limit

What each engine does past the limit **[read]**:

| | Condition | The new element goes | The stack | Text, comments, foster parenting |
|---|---|---|---|---|
| Blink | More than 513 entries counting the root, the new one already pushed, and the parent has a parent | To the parent's parent, so it ends a sibling of the deepest | Keeps growing, so end tags still match | Text unlimited; comments limited; foster parenting not limited |
| WebKit | 512 entries or more, before the push | Pops the current node, then the parent's parent | Capped at 512 | Text unlimited; comments limited |
| Firefox | Stack position past 511 (`html` at 0) | Into the element at 511, "Blink compat" | Keeps growing | Text and comments unlimited; foster parenting not limited |
| html5ever | Only the top 512 of the stack seen | Into the element at 511, for every insertion | Keeps growing | Text and comments limited too |
| Ladybird | None | | | |

- **The spec issue** **[read]**: [whatwg/html#3732](https://github.com/whatwg/html/issues/3732) (comment of Nov 16, 2026) found Gecko and Chromium nesting 513 levels counting `html`, WebKit 512; WebKit's pop makes end tags close the wrong element. Its proposed rule is Gecko's and Chromium's: past the limit elements become siblings at the deepest level, never dropped; end tags match their own element; implied elements follow the same rule; text stays in the element it was written in. A PR is "starting"; Henri Sivonen asked to keep Blink's count exactly.
- **Tests** **[read]**: none in WPT (the issue is labelled "needs tests"); cases at [nicolo-ribaudo/deeply-nested-html](https://github.com/nicolo-ribaudo/deeply-nested-html); WebKit's `fast/parser/block-nesting-cap.html`.
- **Why limit at all**: layout's recursion and the adoption agency's quadratic cost (`TREE_BUILDER.md`, "Why a depth limit").

## The plan

- **Where nodes go: the spec's redirection map with its one entry.** Each insertion compares its parent with the root, and the root's insertions go to the fragment. It follows the spec's steps (rule 4), as Ladybird does, and makes every node in the target's own document from the start. The older way, parse then move, would move nodes between two documents' node pools, which ours cannot do. Blink's and WebKit's fragment-as-root saves one element but changes every "the html element" step, a spec difference with no gain for us.
- **The temporary document** reads its names from the context document's table, as the inert template document does, since the tree builder interns a tag in one and creates the element in the other.
- **The context** is the real element, so annotation-xml's `encoding` is read off it, as WebKit does.
- **The entry point:** `parseFragment(text, context, scripting)` returns the fragment. The WPT runner builds each test's context element in a no-quirks document, parses, and prints the fragment.
- **The depth limit: Blink's**, the user's pick, and the rule the spec issue proposes. In inserting an element, before the insertion: more than 513 entries on the stack and a parent with a parent sends the element to the parent's parent. Text is not limited; comments are, as in Blink. A comment marks the spec difference.
- **Its tests:** our own, since WPT has none: 600 nested `div`s give 513 levels and the rest as siblings; end tags past the limit close their own element; text stays put; the same in a fragment.
- **No fast path** until JS calls `innerHTML` and a measurement asks for one.

**What it costs** **[inf]**: per insertion, one pointer compare (the root) and one size compare (the depth). A fragment parse makes a temporary document with one element: one node chunk, about 6 KB, freed with it. Nothing runs when idle or in the background.
