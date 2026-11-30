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
// setting algorithm leaves at most one), so an option appended last needs no walk of the list (select_element.cpp).
struct SelectState {
    TreePointer<Element> selectedOption = nullptr;
};

} // namespace dom
