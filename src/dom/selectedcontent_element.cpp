#include "dom/selectedcontent_element.h"

#include "dom/clone.h"
#include "dom/document.h"

#include <vector>

namespace dom {

namespace {

bool isHtml(const Node& node, LocalName localName) {
    const Element* element = node.as<Element>();
    return element != nullptr && element->is(Namespace::html, localName);
}

bool hasMultiple(const Element& select) {
    return select.findAttribute(Namespace::none, LocalName::multiple) != nullptr;
}

// The select's descendants that are selectedcontent elements, in tree order.
std::vector<Element*> descendantSelectedcontents(const Element& select) {
    std::vector<Element*> found;
    for (Node* node = nextInTreeOrder(select, select); node != nullptr; node = nextInTreeOrder(*node, select)) {
        if (isHtml(*node, LocalName::selectedcontent)) {
            found.push_back(node->as<Element>());
        }
    }
    return found;
}

// The elements a copy leaves out: script, SVG script, frame, iframe, embed and object.
bool isRemovedFromCopies(const Node& node) {
    const Element* element = node.as<Element>();
    if (element == nullptr) {
        return false;
    }
    return element->is(Namespace::svg, LocalName::script) || isHtml(node, LocalName::script) ||
           isHtml(node, LocalName::frame) || isHtml(node, LocalName::iframe) || isHtml(node, LocalName::embed) ||
           isHtml(node, LocalName::object);
}

// https://html.spec.whatwg.org/multipage/form-elements.html#clone-an-option-into-a-selectedcontent. Shadow trees come
// with the shadow DOM, so the descendants are the tree's own.
void cloneOptionInto(Element& option, Element& selectedcontent) {
    // Step 1.
    Document& document = option.nodeDocument();
    DocumentFragment& documentFragment = document.createDocumentFragment();
    // Step 2: each child cloned with its subtree, appended to the fragment.
    for (const Node* child = option.firstChild(); child != nullptr; child = child->nextSibling()) {
        clone(*child, document, true, &documentFragment);
    }
    // Step 3.
    std::vector<Node*> removedElements;
    for (Node* node = nextInTreeOrder(documentFragment, documentFragment); node != nullptr;
         node = nextInTreeOrder(*node, documentFragment)) {
        if (isRemovedFromCopies(*node)) {
            removedElements.push_back(node);
        }
    }
    // Step 4. An element inside one already removed leaves with it; it is removed from its removed parent all the same.
    for (Node* element : removedElements) {
        remove(*element);
    }
    // Step 5.
    replaceAll(&documentFragment, selectedcontent);
}

// https://html.spec.whatwg.org/multipage/form-elements.html#clear-a-selectedcontent
void clear(Element& selectedcontent) {
    replaceAll(nullptr, selectedcontent);
}

// https://html.spec.whatwg.org/multipage/form-elements.html#update-a-selectedcontent
void updateSelectedcontent(Element& select, Element& selectedcontent) {
    // Step 1.
    if (isSelectedcontentDisabled(selectedcontent)) {
        return;
    }
    // Step 2: the first option of the list with its selectedness true is the select's one selected option, which
    // the selectedness setting algorithm keeps while the select has no multiple attribute, as here.
    Element* option = select.nodeDocument().selectState(select).selectedOption.get();
    // Steps 3 and 4.
    if (option == nullptr) {
        clear(selectedcontent);
    } else {
        cloneOptionInto(*option, selectedcontent);
    }
}

// https://html.spec.whatwg.org/multipage/form-elements.html#recalculate-a-selectedcontent-element's-disabledness
Element* recalculateDisabledness(Element& selectedcontent) {
    SelectedcontentState& state = selectedcontent.nodeDocument().selectedcontentState(selectedcontent);
    // Step 1.
    Element* nearestSelectAncestor = nullptr;
    // Step 2.
    state.disabled = false;
    // Step 3: the parent first.
    for (Node* ancestor = selectedcontent.parent(); ancestor != nullptr; ancestor = ancestor->parent()) {
        // Step 3.1.
        if (isHtml(*ancestor, LocalName::select)) {
            if (nearestSelectAncestor == nullptr) {
                nearestSelectAncestor = ancestor->as<Element>();
                continue;
            }
            state.disabled = true;
            break;
        }
        // Step 3.2.
        if (isHtml(*ancestor, LocalName::option) || isHtml(*ancestor, LocalName::selectedcontent)) {
            state.disabled = true;
            break;
        }
    }
    // Step 4.
    state.cachedSelect = nearestSelectAncestor;
    // Step 5.
    return nearestSelectAncestor;
}

} // namespace

bool isSelectedcontentDisabled(const Element& selectedcontent) {
    const SelectedcontentState* state = selectedcontent.nodeDocument().findSelectedcontentState(selectedcontent);
    return state != nullptr && state->disabled;
}

Element* cachedSelect(const Element& selectedcontent) {
    const SelectedcontentState* state = selectedcontent.nodeDocument().findSelectedcontentState(selectedcontent);
    return state != nullptr ? state->cachedSelect.get() : nullptr;
}

void queueSelectedcontentUpdate(Element& select) {
    SelectState& state = select.nodeDocument().selectState(select);
    // Step 1.
    if (state.pendingSelectedcontentUpdate || descendantSelectedcontents(select).empty()) {
        return;
    }
    // Step 2.
    state.pendingSelectedcontentUpdate = true;
    // Step 3. The state is looked up again when the microtask runs: a map's entries may move as it grows.
    select.nodeDocument().microtaskQueue().queue([&select] {
        // Step 3.1.
        if (!select.nodeDocument().selectState(select).pendingSelectedcontentUpdate) {
            return;
        }
        // Step 3.2.
        updateSelectedcontents(select);
    });
}

void updateSelectedcontents(Element& select) {
    // Step 1.
    select.nodeDocument().selectState(select).pendingSelectedcontentUpdate = false;
    // Step 2.
    if (hasMultiple(select)) {
        return;
    }
    // Steps 3 and 4.
    for (Element* selectedcontent : descendantSelectedcontents(select)) {
        if (!isSelectedcontentDisabled(*selectedcontent)) {
            updateSelectedcontent(select, *selectedcontent);
        }
    }
}

void selectedcontentInsertionSteps(Element& selectedcontent) {
    // Step 1.
    Element* select = recalculateDisabledness(selectedcontent);
    // Step 2.
    if (!isConnected(selectedcontent)) {
        return;
    }
    // Step 3.
    if (isSelectedcontentDisabled(selectedcontent) || select == nullptr || hasMultiple(*select)) {
        return;
    }
    // Step 4.
    queueSelectedcontentUpdate(*select);
}

void selectedcontentPostConnectionSteps(Element& selectedcontent) {
    // Step 1.
    Element* select = cachedSelect(selectedcontent);
    // Step 2.
    if (select == nullptr || !select->nodeDocument().selectState(*select).pendingSelectedcontentUpdate) {
        return;
    }
    // Step 3.
    updateSelectedcontents(*select);
}

void selectedcontentRemovingSteps(Element& selectedcontent) {
    recalculateDisabledness(selectedcontent);
}

} // namespace dom
