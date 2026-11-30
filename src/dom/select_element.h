#pragma once

#include "dom/element.h"

#include <cstdint>
#include <string>
#include <vector>

namespace dom {

// An HTML select's algorithms (https://html.spec.whatwg.org/multipage/form-elements.html#the-select-element), the
// ones its options' steps need.

// https://html.spec.whatwg.org/multipage/form-elements.html#concept-select-size
std::int64_t displaySize(const Element& select);

// https://html.spec.whatwg.org/multipage/form-elements.html#concept-select-option-list. Cost: a walk of the select's
// subtree, past what the spec skips.
std::vector<Element*> listOfOptions(const Element& select);

// https://html.spec.whatwg.org/multipage/form-elements.html#selectedness-setting-algorithm: whether any option's
// selectedness changed. Cost: a walk of the list of options.
bool runSelectednessSettingAlgorithm(Element& select);

// Ours: the same answer as runSelectednessSettingAlgorithm, for a select whose list was settled by the algorithm
// before option joined or left it, found from the select's one selected option without a walk where that option
// decides it: always while a select with a selected option gains or loses an unselected one, so parsing a long list
// costs each option one step rather than a walk. A selected option joining a list that has another, or a list left
// with none selected and a display size of 1, still walks, since tree order or the first enabled option decides.
bool runSelectednessSettingAlgorithmAfter(Element& select, Element& option);

// https://html.spec.whatwg.org/multipage/form-elements.html#reset-a-select's-selectedness. Updating the selectedcontent
// elements comes with selectedcontent.
void resetSelectedness(Element& select, bool hasChanged);

} // namespace dom
