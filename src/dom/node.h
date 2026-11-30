#pragma once

#include "dom/tree_pointer.h"

#include <cstdint>

namespace dom {

class Document;

// https://dom.spec.whatwg.org/#dom-node-nodetype, with the spec's numbers. CDATA sections are XML's only.
enum class NodeType : std::uint8_t {
    element = 1,
    text = 3,
    processingInstruction = 7,
    comment = 8,
    document = 9,
    documentType = 10,
    documentFragment = 11,
};

// Passed to every node's constructor and made only by Document, so a node can only come from its document's create
// functions: one factory, which phase 7's heap replaces without touching the callers.
class CreationKey {
    friend class Document;
    CreationKey() = default;
};

// https://dom.spec.whatwg.org/#interface-node: a node of a document's tree. The document owns its nodes and frees them
// all with itself, so the links own nothing. Five links: the last child is kept rather than found from the first
// (WebKit, Ladybird), 8 bytes for simpler code.
class Node {
public:
    Node(const Node&) = delete;
    Node& operator=(const Node&) = delete;

    NodeType nodeType() const {
        return type;
    }
    Document& nodeDocument() {
        return *document;
    }
    const Document& nodeDocument() const {
        return *document;
    }
    Node* parent() const {
        return parentNode.get();
    }
    Node* firstChild() const {
        return first.get();
    }
    Node* lastChild() const {
        return last.get();
    }
    Node* previousSibling() const {
        return previous.get();
    }
    Node* nextSibling() const {
        return next.get();
    }

    // The node as a T when it is one, else null: the one way down from Node, so no cast goes unchecked.
    template <typename T>
    T* as() {
        return type == T::classType ? static_cast<T*>(this) : nullptr;
    }
    template <typename T>
    const T* as() const {
        return type == T::classType ? static_cast<const T*>(this) : nullptr;
    }

protected:
    Node(NodeType nodeType, Document& owner) : type(nodeType), document(&owner) {}
    ~Node() = default;

private:
    friend void linkChild(Node& node, Node& parent, Node* child);
    friend void remove(Node& node);

    NodeType type;
    TreePointer<Document> document;
    TreePointer<Node> parentNode;
    TreePointer<Node> first;
    TreePointer<Node> last;
    TreePointer<Node> previous;
    TreePointer<Node> next;
};

// https://dom.spec.whatwg.org/#concept-node-insert: node into parent before child, or last when child is null; a
// fragment's children instead of the fragment, leaving it empty. Live ranges, slots, custom elements and mutation
// records come with JS. Pre-insert's validity checks are the caller's (the tree builder builds valid trees; JS's
// appendChild will make them). Throws std::logic_error for what the steps here cannot do: a document, a node of
// another document, or a child that is not parent's.
void insert(Node& node, Node& parent, Node* child);

// https://dom.spec.whatwg.org/#concept-node-append without pre-insert's checks, as insert: node becomes parent's last
// child.
void append(Node& node, Node& parent);

// https://dom.spec.whatwg.org/#concept-node-remove: node leaves its parent, keeping its own children. Throws
// std::logic_error when node has no parent (the spec's step 2 asserts one).
void remove(Node& node);

// https://dom.spec.whatwg.org/#concept-node-replace-all: parent's children are removed, then node (a fragment's
// children, or nothing when null) is inserted in their place.
void replaceAll(Node* node, Node& parent);

// The node after node in tree order (https://dom.spec.whatwg.org/#concept-tree-order) among root's inclusive
// descendants, past node's own descendants when skipDescendants is true; null after the last. Node must be root or
// one of its descendants.
Node* nextInTreeOrder(const Node& node, const Node& root, bool skipDescendants = false);

// https://dom.spec.whatwg.org/#connected: the node's root is a document. Shadow roots, whose hosts lead on up, come
// with the shadow DOM; a template's contents have the contents as their root. Cost: a walk up to the root.
bool isConnected(const Node& node);

} // namespace dom
