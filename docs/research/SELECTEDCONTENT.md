# `selectedcontent`: copying the selected option

Customizable `<select>` ([whatwg/html#10548](https://github.com/whatwg/html/pull/10548), Jul 2025) lets a page put a `<button>` first in a `<select>`, with a `<selectedcontent>` inside it that shows a copy of the selected `<option>`'s children. The tree construction tests check that copy: webkit02.dat's tests 45 to 48, 8 runs (the last of tree builder substep 5). Tags: **[read]** read in the spec or source; **[inf]** inferred.

## What the spec asks

From [the selectedcontent element](https://html.spec.whatwg.org/multipage/form-elements.html#the-selectedcontent-element) and [the option element](https://html.spec.whatwg.org/multipage/form-elements.html#the-option-element) **[read]**:

- **The copy is not tree construction:** the parsing chapter never names `selectedcontent`. The copy comes from the DOM's element steps: insertion, post-connection, removing, moving and attribute change steps on option and selectedcontent, and the option's "children parsed" steps, which the parser runs when it pops an option.
- **Cloning:** the option's children are cloned (subtree), put in a fragment, script, SVG script, frame, iframe, embed and object elements removed from it, then "replace all" puts the fragment into the selectedcontent. No option selected: the selectedcontent is emptied.
- **Which option:** the first in the select's list of options whose selectedness is true. Selectedness starts true when the option has a `selected` attribute; the selectedness setting algorithm keeps the last selected one, or with none selected and a display size of 1 (the `size` attribute, else 1, or 4 with `multiple`), selects the first enabled one. A `multiple` select updates no selectedcontent.
- **Which select:** an option caches its nearest ancestor select (none past a datalist, hr or option; optgroups as the spec says), a selectedcontent its nearest select; a selectedcontent inside another select, an option or a selectedcontent is disabled.
- **Only when connected:** inserting into a tree that is not in a document (a template's contents) updates nothing.
- **Deferred once:** insertion steps set the select's "pending selectedcontent update" and queue a microtask; the post-connection steps, run once the whole inserted subtree is in, do the update and clear the flag, so the microtask then does nothing.

What the four tests need, traced through those steps **[inf]**: `<option>X` gets selected when inserted (the first enabled option), its post-connection copies its children (none yet), and popping it (a later option, or the end of the file) runs its children parsed steps, which copy "X". `<option selected>` later deselects the earlier option and becomes the copy.

## How engines do it

| Engine | Copy during parsing | Deferral | Select found by | Size |
|---|---|---|---|---|
| Chromium | `HTMLOptionElement::FinishParsingChildren` updates the select's selectedcontents if the option is selected and the select not multiple | Pending flag, flushed in `DidNotifySubtreeInsertionsToDocument` (post-insertion); a microtask for atomic moves | Cached ancestor select, kept by `InsertedInto` | `html_selected_content_element.cc` 296 lines |
| WebKit | `HTMLOptionElement::finishParsingChildren` calls `updateSelectedContent(this)`; while the select is still parsing it uses `selectedWithoutUpdate()` "to avoid O(n²) recalculation" | `queueSelectedContentUpdate`, flushed in post-connection steps | `findOwnerSelect`, cached in `m_ownerSelect` | `HTMLSelectedContentElement.cpp` about 150 lines |
| Ladybird | Option's `children_changed` and `inserted`; `clone_node(subtree)` into a fragment, then `replace_all` | None: synchronous | Option caches it; selectedcontent walks ancestors each time | about 110 lines |
| Firefox | Behind the `dom.select.customizable_select.enabled` pref; `BindToTree` schedules the update | A script runner, not a microtask | Walks parents each time | about 115 lines |
| html5ever | Skips the 2 selectedcontent tests it has | | | |

Sources **[read]**: Chromium's `third_party/blink/renderer/core/html/forms/html_option_element.cc` and `html_selected_content_element.cc` (googlesource, main, Nov 30, 2026); WebKit's `Source/WebCore/html/HTMLSelectedContentElement.cpp` and `HTMLOptionElement.cpp`; Ladybird's `Libraries/LibWeb/HTML/HTMLSelectedContentElement.cpp` and `HTMLOptionElement.cpp`; Firefox's `dom/html/HTMLSelectedContentElement.cpp` (all main or master, Nov 30, 2026). Servo's could not be read.

## What it costs

- **The spec's walk is quadratic** **[inf]**: each inserted option runs the selectedness setting algorithm, which walks the whole list of options, so a select of n options costs n²/2 steps while parsing (a 5,000-option list, 12.5 million). WebKit avoids it while parsing; Blink's `OptionInserted` updates incrementally.
- **Exact incremental form** **[inf]**: after the algorithm has run, at most one option is selected, and with a display size of 1 and any enabled option, exactly one. An option appended last then needs no walk: selected, it deselects the one that was; not selected, it becomes selected only when none is and it is enabled with a display size of 1. Anywhere else in the list (moved by the adoption agency), the full walk.
- **The copy:** one clone of the option's children per update, so per selected option while parsing (its insertion, its pop) plus once per later option that changes the selection.
- **Idle:** nothing; per element, a select's flag, an option's cached select and selectedness, a selectedcontent's disabled flag and cached select.

## What our DOM lacks

Element steps called from insert and remove (the DOM's insert steps 7.4 to 12, left "for JS" until now), "connected", cloning a node with its subtree, replace all, and the parser's children parsed steps on popping an element. Every element with DOM steps (script, style, link, img, iframe, form controls) needs the same hooks later.

## The plan's choices

- **Element steps in `dom/`** (the user's pick, Nov 30, 2026): option, select and selectedcontent beside the nodes, called by insert, remove, attribute appends and the parser's children parsed steps, over an interface or a parser-only copy.
- **The microtask** (the user's pick, Nov 30, 2026): with no event loop yet, a small microtask queue per page, which `parseDocument` empties when it ends (the end of the parser's task, where the event loop would run a checkpoint), over updating at once as Ladybird does (the final tree can miss later changes) or leaving queued updates out until JS (a removed option would leave a stale copy). The event loop takes the queue over.
- **Copies never join a select** (the user's pick, Nov 30, 2026): by the spec, an option nested in an option (`<option><div><option selected>x`, which the parser builds) is cloned into the selectedcontent, joins the select there, changes the selection and queues another copy, without end; ours overflowed the stack. Chromium's nearest select (`WalkAncestorsForRelatedParts`, main, Nov 30, 2026) is the spec's, with no guard seen. Ours stops at a selectedcontent, in the nearest select and the list of options alike, as at an hr or datalist, so a copy is only for display. Chosen over a re-entry guard (a copy placed after the options could still end up selected) and waiting on a WHATWG issue behind a depth cap.
