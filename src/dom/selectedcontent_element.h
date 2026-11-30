#pragma once

#include "dom/element.h"

namespace dom {

// An HTML selectedcontent's state and steps, and the select's updates of them
// (https://html.spec.whatwg.org/multipage/form-elements.html#the-selectedcontent-element): a copy of the selected
// option's children, kept by the option's and the selectedcontent's own steps (dom/element_steps.h).

// The selectedcontent's disabled and cached select, false and null for one that was never inserted.
bool isSelectedcontentDisabled(const Element& selectedcontent);
Element* cachedSelect(const Element& selectedcontent);

// https://html.spec.whatwg.org/multipage/form-elements.html#queue-an-update-of-a-select's-descendant-selectedcontent-elements:
// the update runs as a microtask in the page's queue (dom/microtask_queue.h), unless one is pending already. Cost: a
// walk of the select's subtree, for whether it has a selectedcontent.
void queueSelectedcontentUpdate(Element& select);

// Update a select's descendant selectedcontent elements, each a copy of the select's selected option, or emptied
// when none is. Cost: a walk of the select's subtree, then one clone of the option's children per selectedcontent.
void updateSelectedcontents(Element& select);

// The selectedcontent HTML element insertion, post-connection and removing steps. Moving steps come with JS's
// moveBefore.
void selectedcontentInsertionSteps(Element& selectedcontent);
void selectedcontentPostConnectionSteps(Element& selectedcontent);
void selectedcontentRemovingSteps(Element& selectedcontent);

} // namespace dom
