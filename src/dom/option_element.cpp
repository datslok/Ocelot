#include "dom/option_element.h"

#include "dom/document.h"
#include "dom/select_element.h"
#include "dom/selectedcontent_element.h"

#include <cstddef>

namespace dom {

namespace {

bool isHtml(const Node& node, LocalName localName) {
    const Element* element = node.as<Element>();
    return element != nullptr && element->is(Namespace::html, localName);
}

} // namespace

bool selectedness(const Element& option) {
    const OptionState* state = option.nodeDocument().findOptionState(option);
    return state != nullptr && state->selectedness;
}

void setSelectedness(Element& option, bool selectedness) {
    option.nodeDocument().optionState(option).selectedness = selectedness;
}

Element* cachedNearestAncestorSelect(const Element& option) {
    const OptionState* state = option.nodeDocument().findOptionState(option);
    return state != nullptr ? state->cachedNearestAncestorSelect.get() : nullptr;
}

Element* nearestAncestorSelect(const Element& element) {
    // Step 1.
    const Element* ancestorOptgroup = nullptr;
    // Step 2: ancestors in reverse tree order, so the parent first.
    for (Node* ancestor = element.parent(); ancestor != nullptr; ancestor = ancestor->parent()) {
        // Step 2.1, and ours: a selectedcontent too. Its children are a copy of an option's, and a copied option that
        // joined the select would change the selection and queue another copy, without end, for an option nested
        // in an option (the user's pick, docs/research/SELECTEDCONTENT.md).
        if (isHtml(*ancestor, LocalName::datalist) || isHtml(*ancestor, LocalName::hr) ||
            isHtml(*ancestor, LocalName::option) || isHtml(*ancestor, LocalName::selectedcontent)) {
            return nullptr;
        }
        // Step 2.2.
        if (isHtml(*ancestor, LocalName::optgroup)) {
            if (ancestorOptgroup != nullptr) {
                return nullptr;
            }
            ancestorOptgroup = ancestor->as<Element>();
        }
        // Step 2.3.
        if (isHtml(*ancestor, LocalName::select)) {
            return ancestor->as<Element>();
        }
    }
    // Step 3.
    return nullptr;
}

bool isDisabled(const Element& option) {
    // Step 1.
    if (option.findAttribute(Namespace::none, LocalName::disabled) != nullptr) {
        return true;
    }
    // Step 2: the parent first.
    for (const Node* ancestor = option.parent(); ancestor != nullptr; ancestor = ancestor->parent()) {
        // Step 2.1.
        if (isHtml(*ancestor, LocalName::select) || isHtml(*ancestor, LocalName::hr) ||
            isHtml(*ancestor, LocalName::datalist) || isHtml(*ancestor, LocalName::option)) {
            return false;
        }
        // Step 2.2.
        if (isHtml(*ancestor, LocalName::optgroup)) {
            return ancestor->as<Element>()->findAttribute(Namespace::none, LocalName::disabled) != nullptr;
        }
    }
    // Step 3.
    return false;
}

std::array<Element*, 2> updateNearestAncestorSelect(Element& option) {
    // Steps 1 and 2.
    Element* oldSelect = cachedNearestAncestorSelect(option);
    Element* newSelect = nearestAncestorSelect(option);
    // Step 4 before step 3: when they are equal, setting the cache changes nothing, and an option that never had a
    // select keeps no state.
    if (oldSelect == newSelect) {
        return {};
    }
    // Step 3.
    option.nodeDocument().optionState(option).cachedNearestAncestorSelect = newSelect;
    // Step 5.
    std::array<Element*, 2> result{};
    std::size_t count = 0;
    // Step 6.
    for (Element* select : {oldSelect, newSelect}) {
        // Step 6.1.
        if (select == nullptr) {
            continue;
        }
        // Step 6.2, in the form that skips walking the list when the select's selected option decides the answer
        // (select_element.h): the spec's walk on each option inserted makes parsing a long list quadratic.
        const bool hasChanged = runSelectednessSettingAlgorithmAfter(*select, option);
        // Step 6.3.
        if (selectedness(option) || hasChanged) {
            result.at(count++) = select;
        }
    }
    // Step 7.
    return result;
}

namespace {

void queueSelectedcontentUpdates(const std::array<Element*, 2>& selects) {
    for (Element* select : selects) {
        if (select != nullptr) {
            queueSelectedcontentUpdate(*select);
        }
    }
}

} // namespace

void optionInsertionSteps(Element& option) {
    // Step 1.
    const std::array<Element*, 2> selects = updateNearestAncestorSelect(option);
    // Step 2.
    if (!isConnected(option)) {
        return;
    }
    // Step 3.
    queueSelectedcontentUpdates(selects);
}

void optionPostConnectionSteps(Element& option) {
    // Step 1.
    Element* select = cachedNearestAncestorSelect(option);
    // Step 2.
    if (select == nullptr || !select->nodeDocument().selectState(*select).pendingSelectedcontentUpdate) {
        return;
    }
    // Step 3.
    updateSelectedcontents(*select);
}

void optionRemovingSteps(Element& option) {
    // Steps 1 and 2.
    queueSelectedcontentUpdates(updateNearestAncestorSelect(option));
}

void optionChildrenParsedSteps(Element& option) {
    // Step 1.
    Element* select = cachedNearestAncestorSelect(option);
    // Step 2.
    if (select == nullptr || !selectedness(option)) {
        return;
    }
    // Step 3.
    updateSelectedcontents(*select);
}

void optionAttributeChangeSteps(Element& option, LocalName localName, const std::u16string* oldValue,
                                const std::u16string* value) {
    // Step 1.
    if (localName != LocalName::selected && localName != LocalName::disabled) {
        return;
    }
    // Step 2.
    if (oldValue != nullptr && value != nullptr) {
        return;
    }
    // Step 3.
    bool hasChanged = false;
    // Step 4.
    if (localName == LocalName::selected && !option.nodeDocument().optionState(option).dirtiness) {
        // Step 4.1.
        if (oldValue == nullptr && !selectedness(option)) {
            setSelectedness(option, true);
            hasChanged = true;
        }
        // Step 4.2.
        if (value == nullptr && selectedness(option)) {
            setSelectedness(option, false);
            hasChanged = true;
        }
    }
    // Steps 5 and 6.
    Element* select = cachedNearestAncestorSelect(option);
    if (select == nullptr) {
        return;
    }
    // Step 7.
    resetSelectedness(*select, hasChanged);
}

} // namespace dom
