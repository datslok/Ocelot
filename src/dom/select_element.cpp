#include "dom/select_element.h"

#include "base/integer_parsing.h"
#include "dom/document.h"
#include "dom/option_element.h"
#include "dom/selectedcontent_element.h"

#include <optional>

namespace dom {

namespace {

bool isHtml(const Node& node, LocalName localName) {
    const Element* element = node.as<Element>();
    return element != nullptr && element->is(Namespace::html, localName);
}

bool hasMultiple(const Element& select) {
    return select.findAttribute(Namespace::none, LocalName::multiple) != nullptr;
}

bool hasOptgroupBetween(const Node& node, const Node& select) {
    for (const Node* ancestor = node.parent(); ancestor != &select; ancestor = ancestor->parent()) {
        if (isHtml(*ancestor, LocalName::optgroup)) {
            return true;
        }
    }
    return false;
}

} // namespace

std::int64_t displaySize(const Element& select) {
    if (const Attribute* size = select.findAttribute(Namespace::none, LocalName::size)) {
        if (const std::optional<std::int64_t> parsed = base::parseNonNegativeInteger(size->value)) {
            return *parsed;
        }
    }
    return hasMultiple(select) ? 4 : 1;
}

std::vector<Element*> listOfOptions(const Element& select) {
    // Steps 1 and 2.
    std::vector<Element*> options;
    Node* node = select.firstChild();
    // Step 3.
    while (node != nullptr) {
        // Step 3.1.
        if (isHtml(*node, LocalName::option)) {
            options.push_back(node->as<Element>());
        }
        // Steps 3.2 and 3.3, and ours: past a selectedcontent's copy, as the nearest ancestor select stops at one
        // (option_element.cpp).
        const bool skipDescendants = isHtml(*node, LocalName::select) || isHtml(*node, LocalName::hr) ||
                                     isHtml(*node, LocalName::option) || isHtml(*node, LocalName::datalist) ||
                                     isHtml(*node, LocalName::selectedcontent) ||
                                     (isHtml(*node, LocalName::optgroup) && hasOptgroupBetween(*node, select));
        node = nextInTreeOrder(*node, select, skipDescendants);
    }
    // Step 4.
    return options;
}

bool runSelectednessSettingAlgorithm(Element& select) {
    // Step 1.
    if (hasMultiple(select)) {
        return false;
    }
    // Steps 2 to 4.
    bool hasChanged = false;
    Element* firstEnabledOption = nullptr;
    Element* lastSelectedOption = nullptr;
    // Step 5.
    for (Element* option : listOfOptions(select)) {
        // Step 5.1.
        if (selectedness(*option)) {
            if (lastSelectedOption != nullptr) {
                setSelectedness(*lastSelectedOption, false);
                hasChanged = true;
            }
            lastSelectedOption = option;
        }
        // Step 5.2.
        if (firstEnabledOption == nullptr && !isDisabled(*option)) {
            firstEnabledOption = option;
        }
    }
    // Step 6.
    if (lastSelectedOption == nullptr && firstEnabledOption != nullptr && displaySize(select) == 1) {
        setSelectedness(*firstEnabledOption, true);
        hasChanged = true;
        lastSelectedOption = firstEnabledOption;
    }
    // Ours: the one option left selected, for runSelectednessSettingAlgorithmAfter.
    select.nodeDocument().selectState(select).selectedOption = lastSelectedOption;
    // Step 7.
    return hasChanged;
}

// Exact because the list was settled: its one selected option, if any, is the state's. Step 5 then deselects nothing
// unless option joins selected beside another; step 6 selects nothing while one is selected or the display size is
// not 1.
bool runSelectednessSettingAlgorithmAfter(Element& select, Element& option) {
    // Step 1.
    if (hasMultiple(select)) {
        return false;
    }
    SelectState& state = select.nodeDocument().selectState(select);
    const bool inList = cachedNearestAncestorSelect(option) == &select;
    if (!inList && state.selectedOption.get() == &option) {
        state.selectedOption = nullptr;
    }
    if (inList && selectedness(option) && state.selectedOption.get() != &option) {
        if (state.selectedOption) {
            return runSelectednessSettingAlgorithm(select);
        }
        state.selectedOption = &option;
        return false;
    }
    if (state.selectedOption || displaySize(select) != 1) {
        return false;
    }
    return runSelectednessSettingAlgorithm(select);
}

void resetSelectedness(Element& select, bool hasChanged) {
    // Step 1.
    if (runSelectednessSettingAlgorithm(select)) {
        hasChanged = true;
    }
    // Step 2.
    if (!hasChanged) {
        return;
    }
    // Step 3.
    updateSelectedcontents(select);
}

} // namespace dom
