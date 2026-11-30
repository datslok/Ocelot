#pragma once

#include "dom/node.h"

namespace dom {

class Element;

// https://dom.spec.whatwg.org/#interface-documentfragment: a template's contents and fragment parsing's root. Its host
// is the template whose contents it is (https://dom.spec.whatwg.org/#concept-documentfragment-host), else null; shadow
// roots' hosts come with shadow trees.
class DocumentFragment final : public Node {
public:
    static constexpr NodeType classType = NodeType::documentFragment;

    DocumentFragment(CreationKey, Document& owner, Element* host) : Node(classType, owner), hostElement(host) {}

    Element* host() const {
        return hostElement.get();
    }

private:
    TreePointer<Element> hostElement;
};

} // namespace dom
