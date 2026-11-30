#pragma once

#include "dom/node.h"

namespace dom {

// https://dom.spec.whatwg.org/#concept-node-clone: a copy of node made by document, with its subtree when asked,
// appended to parent when one is given (which must be document's). A template's cloning steps copy its contents too.
// Names are interned again when document's table is not node's. The subtree is walked without recursion, so no depth
// overflows the stack. Custom element registries and shadow roots come with JS and the shadow DOM. Throws
// std::logic_error for a document: step 1 asserts one is never cloned into another, and copying a document itself
// comes with JS's cloneNode.
Node& clone(const Node& node, Document& document, bool subtree, Node* parent = nullptr);

} // namespace dom
