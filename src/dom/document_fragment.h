#pragma once

#include "dom/node.h"

namespace dom {

// https://dom.spec.whatwg.org/#interface-documentfragment: a template's contents and fragment parsing's root. Its host
// comes with shadow trees.
class DocumentFragment final : public Node {
public:
    static constexpr NodeType classType = NodeType::documentFragment;

    DocumentFragment(CreationKey, Document& owner) : Node(classType, owner) {}
};

} // namespace dom
