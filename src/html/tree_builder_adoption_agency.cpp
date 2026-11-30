#include "html/tree_builder.h"

#include "html/element_categories.h"

#include <cstddef>
#include <utility>
#include <vector>

// https://html.spec.whatwg.org/multipage/parsing.html#adoption-agency-algorithm: how "in body" closes a formatting
// element that other elements were opened inside, as in "<b>1<p>2</b>3". The sanitizer's steps (4.12, 4.13, 4.18.8
// to 4.18.10, 4.21, 4.27, 4.28, 4.31, 4.32) and fragment parser aborts are left out: without a sanitizer
// configuration or a redirection map every action is "Keep" and every redirect list empty. Cost: at most 8 rounds,
// each a walk of the stack between the formatting element and the furthest block, and moving the furthest block's
// children once.

namespace html {

namespace {

// https://dom.spec.whatwg.org/#concept-tree-host-including-inclusive-ancestor: up through parents, and from a
// template's contents on to the template.
bool isHostIncludingInclusiveAncestor(const dom::Node& ancestor, const dom::Node& node) {
    const dom::Node* current = &node;
    while (current != nullptr) {
        if (current == &ancestor) {
            return true;
        }
        const dom::DocumentFragment* fragment = current->as<dom::DocumentFragment>();
        current = fragment != nullptr ? fragment->host() : current->parent();
    }
    return false;
}

} // namespace

void TreeBuilder::runAdoptionAgency() {
    // Steps 1 and 2.
    const dom::LocalName subject = tagName;
    if (isHtml(openElements.currentNode(), subject) && !activeFormattingElements.contains(openElements.currentNode())) {
        openElements.pop();
        return;
    }
    // Steps 3 and 4: at most 8 rounds.
    constexpr int outerLoopLimit = 8;
    for (int outerLoopCounter = 0; outerLoopCounter < outerLoopLimit; ++outerLoopCounter) {
        // Step 4.3.
        dom::Element* formattingElement = activeFormattingElements.findAfterLastMarker(subject);
        if (formattingElement == nullptr) {
            return inBodyAnyOtherEndTag();
        }
        // Steps 4.4 and 4.5; 4.6 is only a parse error.
        if (!openElements.contains(*formattingElement)) {
            activeFormattingElements.remove(*formattingElement);
            return;
        }
        if (!openElements.hasInScope(*formattingElement, Scope::normal)) {
            return;
        }
        // Step 4.7: the special element nearest the formatting element, below it in the stack.
        dom::Element* furthestBlock = nullptr;
        for (std::size_t index = openElements.indexOf(*formattingElement) + 1; index < openElements.size(); ++index) {
            if (isSpecial(openElements.at(index))) {
                furthestBlock = &openElements.at(index);
                break;
            }
        }
        // Step 4.8.
        if (furthestBlock == nullptr) {
            openElements.popUntil(*formattingElement);
            activeFormattingElements.remove(*formattingElement);
            return;
        }
        adoptIntoFurthestBlock(*formattingElement, *furthestBlock);
    }
}

// Steps 4.9 to 4.30: the formatting elements between the two are copied into a chain that takes the furthest block, the
// chain goes where the formatting element's parent would take a child, and a copy of the formatting element takes the
// furthest block's children.
void TreeBuilder::adoptIntoFurthestBlock(dom::Element& formattingElement, dom::Element& furthestBlock) {
    // Step 4.9. The formatting element is never the html element, so one is above it.
    dom::Element& commonAncestor = openElements.at(openElements.indexOf(formattingElement) - 1);
    // Step 4.10: the bookmark is the formatting element's own place until it moves after a new element.
    const dom::Element* bookmarkAfter = nullptr;
    // Step 4.11.
    std::size_t nodeIndex = openElements.indexOf(furthestBlock);
    dom::Element* lastNode = &furthestBlock;
    // Steps 4.14 and 4.15.
    const InsertionLocation initial = adjustedInsertionLocation(appropriatePlaceForInserting(&commonAncestor));
    if (initial.referenceChild != nullptr && initial.referenceChild->parent() != initial.parent) {
        lastNode = nullptr;
    }
    // Steps 4.16 to 4.18; 4.17's bookmarkMoved is bookmarkAfter being set.
    for (int innerLoopCounter = 1;; ++innerLoopCounter) {
        // Step 4.18.2: the element above node, or above where node was before it was removed: the same index.
        --nodeIndex;
        dom::Element* node = &openElements.at(nodeIndex);
        // Steps 4.18.3 to 4.18.5.
        if (node == &formattingElement) {
            break;
        }
        if (innerLoopCounter > 3 && activeFormattingElements.contains(*node)) {
            activeFormattingElements.remove(*node);
        }
        if (!activeFormattingElements.contains(*node)) {
            openElements.removeAt(nodeIndex);
            continue;
        }
        // Step 4.18.6.
        const std::size_t listIndex = activeFormattingElements.indexOf(*node);
        dom::Element& newElement = createElementForToken(
            node->localName(), activeFormattingElements.at(listIndex).attributes, dom::Namespace::html, commonAncestor);
        activeFormattingElements.replace(listIndex, newElement);
        openElements.replace(nodeIndex, newElement);
        finishParsingChildren(*node);
        node = &newElement;
        // Step 4.18.7.
        if (bookmarkAfter == nullptr) {
            bookmarkAfter = node;
        }
        // Step 4.18.11, "Keep".
        if (lastNode != nullptr) {
            dom::append(*lastNode, *node);
        }
        lastNode = node;
    }
    // Steps 4.19 to 4.23: lastNode leaves its parent and goes where commonAncestor would take a child.
    const auto [target, referenceChild] = adjustedInsertionLocation(appropriatePlaceForInserting(&commonAncestor));
    const bool referenceChildIsTargets = referenceChild == nullptr || referenceChild->parent() == target;
    if (lastNode != nullptr && lastNode->parent() != nullptr && referenceChildIsTargets) {
        dom::remove(*lastNode);
    }
    if (lastNode != nullptr && lastNode->parent() == nullptr && !isHostIncludingInclusiveAncestor(*lastNode, *target) &&
        !isDocumentWithElementChild(*target) && referenceChildIsTargets) {
        dom::insert(*lastNode, *target, referenceChild);
    }
    // Step 4.24. The attributes are copied: the formatting element's entry goes in the next step.
    const std::size_t formattingListIndex = activeFormattingElements.indexOf(formattingElement);
    std::vector<Attribute> attributes = activeFormattingElements.at(formattingListIndex).attributes;
    dom::Element& newElement =
        createElementForToken(formattingElement.localName(), attributes, dom::Namespace::html, furthestBlock);
    // Step 4.25: newElement takes the bookmark's place.
    if (bookmarkAfter == nullptr) {
        activeFormattingElements.replace(formattingListIndex, newElement);
    } else {
        activeFormattingElements.remove(formattingElement);
        activeFormattingElements.insert(activeFormattingElements.indexOf(*bookmarkAfter) + 1, newElement,
                                        std::move(attributes));
    }
    // Step 4.26.
    openElements.remove(formattingElement);
    openElements.insert(openElements.indexOf(furthestBlock) + 1, newElement);
    // Steps 4.29 and 4.30, "Keep": the adjusted location of (furthestBlock, null) is furthestBlock itself without a
    // redirection map (a template is never a furthest block: it ends the scope the formatting element is in), and an
    // element is not a Document.
    while (dom::Node* child = furthestBlock.firstChild()) {
        dom::append(*child, newElement);
    }
    dom::append(newElement, furthestBlock);
}

} // namespace html
