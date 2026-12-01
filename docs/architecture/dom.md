# DOM

Covers: `src/dom/`, `tools/generate_dom_names.py`, `tools/test_generate_dom_names.py`

The DOM spec's nodes (https://dom.spec.whatwg.org/), the parts the HTML tree builder needs, built in phase 2's order (`ROADMAP.md`). Layer 4, beside `html/`, which calls it directly. The research and the user's picks are `docs/research/TREE_BUILDER.md`.

## Nodes (`dom/node.h`, `dom/element.h`, `dom/character_data.h`, `dom/document_type.h`, `dom/document_fragment.h`)

- **The types:** Document, DocumentType, DocumentFragment, Element, and Text, Comment and ProcessingInstruction, which share CharacterData's data. `nodeType()` gives the spec's numbers; `as<T>()` gives the node as a T or null, the one way down from Node, so no cast goes unchecked.
- **Five links:** parent, first child, last child, previous and next sibling. The last child is kept, not found from the first (WebKit, Ladybird). Every link is a `TreePointer` (`dom/tree_pointer.h`), a plain pointer that owns nothing, so phase 7's garbage-collected heap changes its width and rewriting in that one type.
- **Each node knows its document** (`nodeDocument()`), a field, as Ladybird and Servo.
- **A view-source document** (`isViewSource()`, set by `html::buildSourceDocument`) is styled by its own sheet after HTML's, as Chromium's `Document::IsViewSource`.
- **Strings are UTF-16** (`std::u16string`), as the tokenizer's tokens, so nothing is converted between them.
- **Attributes** are a list per element (namespace, prefix, local name, value), found by namespace and local name. The spec's Attr objects come with JS. An element's prefix is always null from the parser, so it has none yet.

## Changing the tree (`dom/node.h`)

`insert(node, parent, child)`, `append(node, parent)`, `remove(node)` and `replaceAll(node, parent)`, the spec's insert, append, remove and replace all with only the steps built so far, step numbers in the comments; `isConnected(node)`, whether the node's root is a document.

- **Moving a node** (the adoption agency's) is an insert: adopt's step 2 removes it from its old parent first.
- **A fragment** inserted puts its children in its place, in order, all taken out of it first, and stays empty.
- **Element steps:** insert runs the insertion steps of each inserted node and every node below it, in tree order, each node once it is linked, then the post-connection steps of those that are connected, gathered first since a step may change the tree (only nodes that have such steps are gathered, so the parser's inserts allocate nothing); remove runs the removing steps of the removed node, then of each node below it. `nextInTreeOrder(node, root)` is the walk, without recursion.
- **Connected** walks up to the root: a template's contents are their own root, so nothing in them is connected. Shadow roots' hosts come with the shadow DOM.
- **Left for JS:** live ranges, slots, custom elements, mutation records, moving a node to another document, and pre-insert's validity checks. The tree builder only builds valid trees.
- **Refused** with `std::logic_error` (a programmer's error): a document inserted, a node of another document, a child that is not the parent's or is the node itself, removing a node without a parent.

## Element steps (`dom/element_steps.h`)

The steps other specs give elements: `runInsertionSteps`, `runPostConnectionSteps` and `runRemovingSteps`, called by insert and remove; `runAttributeChangeSteps`, which appending an attribute runs (the DOM's append step 4, after the attribute is in the list); and `runChildrenParsedSteps`, which the parser runs when it finishes parsing an element's children (`tree-builder.md`). Each is a switch on the element's namespace and local name; only HTML's option and selectedcontent define steps yet. Moving steps come with JS's `moveBefore`.

## Option and select (`dom/option_element.h`, `dom/select_element.h`)

HTML's option and select algorithms the steps need, step numbers in the comments (`docs/research/SELECTEDCONTENT.md`).

- **The nearest select:** an option's nearest ancestor select stops at a datalist, hr, option or a second optgroup; the insertion and removing steps update the option's cached one, and when it changes, run the selectedness setting algorithm on the select it left and the one it joined.
- **Selectedness:** a `selected` attribute appended sets it (the option's attribute change steps), and resets the option's select when it has one. The algorithm keeps the last selected option of the select's list of options, or, with none selected and a display size of 1, selects the first that is not disabled (by itself or its optgroup). A `multiple` select is left as it is.
- **Display size:** the `size` attribute parsed as a non-negative integer (`base/integer_parsing.h`), else 4 with `multiple`, else 1. A size of 0 counts as 0, as the spec says, so it selects nothing.
- **The shortcut:** the spec's algorithm walks the whole list for every option inserted, n²/2 steps for a list of n. `runSelectednessSettingAlgorithmAfter` gives the same answer from the select's one selected option, kept in its state, without a walk wherever that option decides it: any option joining or leaving a select that keeps a selected one, and any option a display size other than 1 ignores. It still walks when a selected option joins a list that has one (tree order decides which stays) and when none is selected and the display size is 1 (the first enabled option decides).
- **Exact because moves run the steps:** the list is settled after each insert and remove, since a move is a remove then an insert, so its one selected option is the state's. JS's `moveBefore`, whose moving steps run no algorithm, will have to keep that true.
- **The state:** an option's cached select, selectedness and dirtiness, and a select's selected option, are kept in the document's maps by the element (`dom/select_state.h`), as template contents are: no other element grows.
- **Copies never join a select** (ours, the user's pick): the nearest select stops at a selectedcontent, and the list of options skips one, as at an hr or datalist. By the spec, an option nested in the selected one would be copied, join the select, change the selection and queue another copy, without end.
- **Left for JS:** the select's attribute change steps (`size` and `multiple` changing or removed; appends alone change nothing they would), dirtiness, which only scripts and the user set, and `option.selected`.

## Selectedcontent (`dom/selectedcontent_element.h`)

A selectedcontent inside a select's button shows a copy of the select's selected option's children.

- **Disabled and its select:** recalculated on insert and remove: its nearest select is cached, and it is disabled inside an option, another selectedcontent or a second select. A disabled one is never updated.
- **The copy:** the selected option's children cloned with their subtrees into a fragment, script, SVG script, frame, iframe, embed and object elements removed from it, then put in by replace all; emptied when no option is selected. A `multiple` select updates none. The selected option is the select's state's (`dom/select_state.h`), which the selectedness setting algorithm keeps.
- **When:** an option's insertion and removing steps queue an update when its select's selection changed or it is selected (a selectedcontent's insertion steps too), setting the select's pending flag; the post-connection steps of the option or selectedcontent then update at once, once for everything inserted together. An option's children parsed steps update when it is selected, so the copy shows the children the parser gave it. A pending flag still set at the next microtask checkpoint updates then: a removed option.
- **Only when connected:** inserting into a tree outside a document (a template's contents) queues nothing.

## The microtask queue (`dom/microtask_queue.h`)

The HTML spec's microtask queue for one page, shared by its document, the inert template document and the fragment parser's temporary documents (the user's pick, `docs/research/SELECTEDCONTENT.md`): `queue(microtask)` and `performCheckpoint()`, which runs every microtask, those queued meanwhile too, oldest first, and does nothing when called from inside one. With no event loop yet, `html::parseDocument` and `parseDocumentBytes` perform the checkpoint when parsing ends, the end of the parser's task; the event loop takes the queue over in phase 7.

## Cloning (`dom/clone.h`)

`clone(node, document, subtree, parent)`, the spec's clone: a copy made by `document`, with its subtree when asked, appended to `parent` when given.

- **Each kind of node:** an element with its attributes, text, comments, processing instructions, doctypes, fragments; a document is refused (step 1's assert; copying one comes with JS's cloneNode).
- **A template's cloning steps:** with the subtree, its contents' children are copied into the copy's own contents, which the template's creation made.
- **Names** are interned again when the target document's table is not the source's, so an id keeps meaning the same name.
- **No recursion:** the nodes still to copy wait on a stack, in tree order, so no depth overflows the call stack.

## Template contents (`dom/document.cpp`)

- **Made with the element:** the document creating an HTML `template` gives it its contents (HTML's "template contents"), a fragment whose `host()` is the template; `document.templateContents(element)` finds it, null for any other element.
- **In an inert document:** the contents belong to the page's "associated inert template document", made with the first template and owned by the page's document, so a page without templates pays nothing. A template inside contents gets its contents in that same inert document, its own owner.
- **One names table:** the inert document reads and interns names in the page's table, since the tree builder interns a tag in the page's document and may create its element in the inert one. `createDocumentSharingNames()` makes another such document, not inert, sharing the table and the microtask queue: the fragment parser's temporary one (`tree-builder.md`).
- **A lookup, not a link:** each template's contents are kept in a hash map by the template, so no element grows by 8 bytes for what few elements are; only looked up, never iterated, so address order never shows. Phase 7's moving collector rehashes it.

## Owning the nodes (`dom/document.h`, `dom/node_pool.h`)

- **One factory:** a node's constructor takes a `CreationKey` only Document makes, so nodes come only from the document's `create` functions. Phase 7's heap replaces the pools behind them without changing a caller.
- **A pool per type:** chunks of 64 nodes (about 6 KB for elements), one allocation per chunk, none freed one by one. Nodes never move, so pointers stay valid through the adoption agency's moves. Without JS nothing deletes a node, so nothing is lost.
- **Freed with the document** in a flat loop over the chunks, so a tree of any depth dies without recursion (a test frees one 100,000 deep).
- **The document's mode:** no-quirks, quirks or limited-quirks (`DocumentMode`), set by the tree builder from the DOCTYPE.

## Names (`dom/local_name_table.h`, `src/dom/known_names.txt`)

- **The known names:** `src/dom/known_names.txt` lists 515 local names: the HTML spec's element and attribute indexes, its event handler attributes, the obsolete, MathML and SVG elements the tree construction rules name, the camel-case forms of its SVG and MathML adjustment tables, the foreign attributes' prefixes and local names and the common SVG shapes and attributes. Tags and attributes share one list, so `title` has one id.
- **Generated:** `tools/generate_dom_names.py` writes `build/<preset>/generated/dom/known_names.h` and `.cpp` at build time: `enum class LocalName`, one enumerator per name (dashes to camel case, `acceptCharset`; a C++ keyword gets an underscore, `template_`), and `knownLocalNames`, sorted by UTF-16 code units, each name at its enumerator's position. It refuses anything but ASCII letters, digits and inner dashes, and two names with one enumerator.
- **A document's table** (`LocalNameTable`, in each Document): a known name's id is its position, found by a binary search; a name not listed gets the next id past them the first time the document meets it, kept in a deque so its text never moves, found again by a hash map. Per document, so a page making up names grows only its own memory, freed with it. Moving a node to another document will re-intern its names (with JS).
- **Comparing ids:** the tree builder's rules compare `LocalName` values and namespaces (`element.is(Namespace::html, LocalName::p)`), never strings.

## Printing a tree (`dom/tree_printer.h`)

`printTree(parent)` writes the tree below a node as html5lib's tree construction tests do (WPT's `html/syntax/parsing/*.dat`), in UTF-8 (`base::encodeUtf8`, a lone surrogate as U+FFFD): a line per node, `| ` and two spaces per level.

`printedName(element)` is an element's name as these lines print it (`svg circle`), shared with the box tree's printer (`docs/architecture/layout.md`).

| Node | Line |
|---|---|
| Element | `<name>`, `<svg name>` or `<math name>`, then its attributes a level deeper, sorted by their printed name: `name="value"`, or `xlink href`, `xml lang`, `xmlns xlink` in those namespaces |
| Text | `"data"` |
| Comment | `<!-- data -->` |
| DocumentType | `<!DOCTYPE name>`, or `<!DOCTYPE name "public" "system">` when either identifier is there |
| ProcessingInstruction | `<?target data?>` |

| A template's contents | `content` a level below the template, before the template's own children, then the contents' nodes a level deeper |

The nodes still to print wait on a stack, not in recursion, so no depth overflows the call stack.

## Cost

- **Per node** (measured, 64-bit): 56 bytes for the links, type and document; an element 88 plus 48 per attribute and the value's text, a text node 88 plus its text past 7 characters (libstdc++ keeps shorter strings inside). About 150 KB for a median page of 594 elements.
- **Per name:** a binary search over 515 names, at most 10 comparisons; an unknown name, one hash lookup.
- **Per template:** a fragment of 64 bytes and its map entry; the inert document once, 472 bytes empty (measured).
- **Per insert and remove:** a walk of the subtree moved, for its element steps: one step for a node the parser inserts, which has no children yet.
- **Per option, select and selectedcontent:** a map entry, for options only once they join a select or have a `selected` attribute. Each option inserted costs one step against its select's selected option, a walk only in the cases the shortcut names; a select of options all disabled walks each time, quadratic, as the spec's algorithm always is. Queueing an update walks the select's subtree for a selectedcontent; each update walks it again, then clones the selected option's children once per selectedcontent: for a selected option, at its insertion and when the parser finishes it, and once per later change of selection.
- **Per microtask:** a `std::function` until it runs; nothing while none is queued.
- **Idle and in the background:** nothing runs; the nodes stay until their document goes.

## Tests

In `dom_tests.exe` (`testing.md`) and `tests.exe` alike.

- **`tests/dom_tree_test.cpp`:** appending and inserting before, removing from each place, a removed node keeping its children, moves within and between parents, a fragment's children inserted, replace all with a node, a fragment or nothing, connected, the refusals, `as<T>()`, attributes by namespace, `appendData`, a 100,000-deep tree freed. Trees are one-letter text nodes, a child list read both ways as `"abc"`.
- **`tests/node_pool_test.cpp`:** each node destroyed once across three chunks, addresses that never move, an empty pool.
- **`tests/local_name_table_test.cpp`:** known names and their enumerators, the table sorted, unknown names' ids, a name's text kept as 1000 more arrive, case kept, an id never given refused.
- **`tests/tree_printer_test.cpp`:** each kind of node at its depth, foreign names and sorted attributes, UTF-8 and unknown names, DOCTYPE identifiers, climbing back up and printing below any node, a template's contents before its own children.
- **`tests/dom_clone_test.cpp`:** a subtree or one node, attributes in a namespace, a doctype, appending to the parent given, another document's names, a template's contents, a document refused.
- **`tests/select_option_test.cpp`:** the nearest select past each kind of ancestor and cached on insert, cleared on remove of the option or a node above it, options below an inserted node or in a fragment, the `selected` attribute appended early and late, the first enabled option, the last selected in tree order, `multiple`, display sizes, removing and moving the selected option, an enabled option joining a list of disabled ones. The parser's side is in `tests/tree_builder_test.cpp`.
- **`tests/selectedcontent_test.cpp`:** the microtask queue's order, a checkpoint inside one, the queue shared with template contents; disabledness inside an option, a selectedcontent and a second select, and after removal; the copy on insert, without scripts, SVG scripts, frames, iframes, embeds and objects, emptied with no option selected, none in a `multiple` select, on children parsed for a selected option only, at the checkpoint after a removal with one microtask for two, nothing until connected, on a reset, and a nested option copied once without joining. The parser's side, the checkpoint when parsing ends and an option the adoption agency closes, is in `tests/tree_builder_test.cpp`.
- **`tests/template_contents_test.cpp`:** contents hosted by an HTML template only, one inert document for them all and its own owner, the names table shared.
- **`tools/test_generate_dom_names.py`:** the generator's reading, refusals, enumerators and output.
