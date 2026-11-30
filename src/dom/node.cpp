#include "dom/node.h"

#include <stdexcept>

namespace dom {

namespace {

// https://dom.spec.whatwg.org/#concept-node-adopt, the part within one document: step 2, a node with a parent leaves
// it. Step 3, a node moving to another document, comes with JS (adoptNode); it will re-intern the node's names in the
// new document's LocalNameTable.
void adopt(Node& node, Document& document) {
    if (&node.nodeDocument() != &document) {
        throw std::logic_error("adopt: moving a node to another document comes with JS");
    }
    if (node.parent() != nullptr) {
        remove(node);
    }
}

} // namespace

void insert(Node& node, Node& parent, Node* child) {
    if (node.nodeType() == NodeType::documentFragment || node.nodeType() == NodeType::document) {
        throw std::logic_error("insert: a fragment's children or a document are not inserted yet");
    }
    if (child != nullptr && (child->parent() != &parent || child == &node)) {
        throw std::logic_error("insert: child must be another of parent's children");
    }
    // Steps 1 to 6 are a fragment's children, live ranges and the mutation record's previous sibling: none yet.
    // Step 7.1.
    adopt(node, parent.nodeDocument());
    node.parentNode = &parent;
    node.next = child;
    // Step 7.2: append node to parent's children.
    if (child == nullptr) {
        node.previous = parent.last;
        if (parent.last) {
            parent.last->next = &node;
        } else {
            parent.first = &node;
        }
        parent.last = &node;
        return;
    }
    // Step 7.3: insert node into parent's children before child. Steps 7.4 to 12 (slots, custom elements, mutation
    // records, insertion steps) come with JS.
    node.previous = child->previous;
    if (child->previous) {
        child->previous->next = &node;
    } else {
        parent.first = &node;
    }
    child->previous = &node;
}

void append(Node& node, Node& parent) {
    insert(node, parent, nullptr);
}

void remove(Node& node) {
    // Steps 1 and 2.
    Node* parent = node.parent();
    if (parent == nullptr) {
        throw std::logic_error("remove: the node has no parent");
    }
    // Steps 3 to 6 tell live ranges and NodeIterators, and keep the mutation record's siblings: none yet.
    // Step 7: remove node from its parent's children.
    if (node.previous) {
        node.previous->next = node.next;
    } else {
        parent->first = node.next;
    }
    if (node.next) {
        node.next->previous = node.previous;
    } else {
        parent->last = node.previous;
    }
    node.parentNode = nullptr;
    node.previous = nullptr;
    node.next = nullptr;
    // Steps 8 to 17 (slots, custom elements, removing steps, mutation records) come with JS.
}

} // namespace dom
