#pragma once

#include "dom/tree_pointer.h"

namespace dom {

class Element;

// What an HTML option keeps (https://html.spec.whatwg.org/multipage/form-elements.html#the-option-element), in its
// document's map by the option, so no other element grows by it.
struct OptionState {
    TreePointer<Element> cachedNearestAncestorSelect = nullptr;
    bool selectedness = false;
    bool dirtiness = false;
};

// What an HTML select keeps, in its document's map by the select. The selected option is ours, not the spec's: the
// one option of its list of options whose selectedness is true, while it has no multiple attribute (the selectedness
// setting algorithm leaves at most one), so most options joining or leaving the list need no walk of it
// (select_element.h).
struct SelectState {
    TreePointer<Element> selectedOption = nullptr;
    bool pendingSelectedcontentUpdate = false;
};

// What an HTML selectedcontent keeps
// (https://html.spec.whatwg.org/multipage/form-elements.html#the-selectedcontent-element), in its document's map.
struct SelectedcontentState {
    TreePointer<Element> cachedSelect = nullptr;
    bool disabled = false;
};

} // namespace dom
