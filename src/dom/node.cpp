#include "dom/node.h"

#include "dom/element_steps.h"

#include <stdexcept>
#include <vector>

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

// Steps 7.1 to 7.3 for one node: adopt it, then put it in parent's children before child.
void linkChild(Node& node, Node& parent, Node* child) {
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
    // Step 7.3: insert node into parent's children before child.
    node.previous = child->previous;
    if (child->previous) {
        child->previous->next = &node;
    } else {
        parent.first = &node;
    }
    child->previous = &node;
}

namespace {

// Insert's step 7 for one node: steps 7.1 to 7.3 link it, step 7.7.3 runs the insertion steps of it and each node
// below it, in tree order. Steps 7.4 to 7.6 (slots) and 7.7.1 and 7.7.2 (custom elements) come with JS.
void insertOne(Node& node, Node& parent, Node* child) {
    linkChild(node, parent, child);
    for (Node* each = &node; each != nullptr; each = nextInTreeOrder(*each, node)) {
        runInsertionSteps(*each);
    }
}

// Steps 10 and 11: the nodes with post-connection steps among those inserted and the nodes below them, in tree order,
// gathered before any step runs, since a step may change the tree. Only those are kept, the rest doing nothing, so
// the list allocates nothing for the parser's inserts but an option's or selectedcontent's.
void gatherPostConnection(Node& node, std::vector<Node*>& staticNodeList) {
    for (Node* each = &node; each != nullptr; each = nextInTreeOrder(*each, node)) {
        if (hasPostConnectionSteps(*each)) {
            staticNodeList.push_back(each);
        }
    }
}

// Step 12.
void runPostConnection(const std::vector<Node*>& staticNodeList) {
    for (Node* each : staticNodeList) {
        if (isConnected(*each)) {
            runPostConnectionSteps(*each);
        }
    }
}

} // namespace

// Steps 5 and 6 (live ranges, the mutation record's previous sibling) and 8 and 9 (mutation records, children changed
// steps) come with JS.
void insert(Node& node, Node& parent, Node* child) {
    if (node.nodeType() == NodeType::document) {
        throw std::logic_error("insert: a document is never inserted");
    }
    if (child != nullptr && (child->parent() != &parent || child == &node)) {
        throw std::logic_error("insert: child must be another of parent's children");
    }
    std::vector<Node*> staticNodeList;
    // Steps 1 to 4: a fragment's children, all taken out of it first.
    if (node.nodeType() == NodeType::documentFragment) {
        std::vector<Node*> nodes;
        for (Node* each = node.firstChild(); each != nullptr; each = each->nextSibling()) {
            nodes.push_back(each);
        }
        for (Node* each : nodes) {
            remove(*each);
        }
        // Step 7.
        for (Node* each : nodes) {
            insertOne(*each, parent, child);
        }
        for (Node* each : nodes) {
            gatherPostConnection(*each, staticNodeList);
        }
        runPostConnection(staticNodeList);
        return;
    }
    insertOne(node, parent, child);
    gatherPostConnection(node, staticNodeList);
    runPostConnection(staticNodeList);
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
    // Steps 8 to 12 (slots, custom elements) come with JS.
    // Step 13.
    runRemovingSteps(node);
    // Step 14: the descendants in tree order; step 14.1's custom elements come with JS.
    for (Node* descendant = nextInTreeOrder(node, node); descendant != nullptr;
         descendant = nextInTreeOrder(*descendant, node)) {
        runRemovingSteps(*descendant);
    }
    // Steps 15 to 17 (observers, mutation records, children changed steps) come with JS.
}

void replaceAll(Node* node, Node& parent) {
    // Steps 1 to 4 gather the mutation record's nodes, step 7 queues it: records come with JS.
    // Step 5.
    while (Node* child = parent.firstChild()) {
        remove(*child);
    }
    // Step 6.
    if (node != nullptr) {
        insert(*node, parent, nullptr);
    }
}

Node* nextInTreeOrder(const Node& node, const Node& root, bool skipDescendants) {
    if (!skipDescendants && node.firstChild() != nullptr) {
        return node.firstChild();
    }
    for (const Node* each = &node; each != &root; each = each->parent()) {
        if (each->nextSibling() != nullptr) {
            return each->nextSibling();
        }
    }
    return nullptr;
}

bool isConnected(const Node& node) {
    const Node* root = &node;
    while (root->parent() != nullptr) {
        root = root->parent();
    }
    return root->nodeType() == NodeType::document;
}

} // namespace dom
