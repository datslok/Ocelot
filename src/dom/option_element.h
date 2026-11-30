#pragma once

#include "dom/element.h"

#include <array>
#include <string>

namespace dom {

// An HTML option's state and steps (https://html.spec.whatwg.org/multipage/form-elements.html#the-option-element),
// run by the DOM's element steps (dom/element_steps.h). The state lives in the option's document
// (dom/select_state.h): an option never inserted nor given a selected attribute has none, and reads as false and null.

// https://html.spec.whatwg.org/multipage/form-elements.html#concept-option-selectedness
bool selectedness(const Element& option);
void setSelectedness(Element& option, bool selectedness);

// https://html.spec.whatwg.org/multipage/form-elements.html#cached-nearest-ancestor-select-element
Element* cachedNearestAncestorSelect(const Element& option);

// https://html.spec.whatwg.org/multipage/form-elements.html#option-element-nearest-ancestor-select, for any element.
// Cost: a walk up to the select, or to the root when there is none.
Element* nearestAncestorSelect(const Element& element);

// https://html.spec.whatwg.org/multipage/form-elements.html#concept-option-disabled
bool isDisabled(const Element& option);

// https://html.spec.whatwg.org/multipage/form-elements.html#update-an-option's-nearest-ancestor-select: the selects
// whose selectedcontent elements need updating, null where fewer than two do.
std::array<Element*, 2> updateNearestAncestorSelect(Element& option);

// The option HTML element insertion, post-connection, removing, attribute change and children parsed steps. Moving
// steps come with JS's moveBefore.
void optionInsertionSteps(Element& option);
void optionPostConnectionSteps(Element& option);
void optionRemovingSteps(Element& option);
void optionChildrenParsedSteps(Element& option);
void optionAttributeChangeSteps(Element& option, LocalName localName, const std::u16string* oldValue,
                                const std::u16string* value);

} // namespace dom
