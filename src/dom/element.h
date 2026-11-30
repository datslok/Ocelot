#pragma once

#include "dom/known_names.h"
#include "dom/namespace.h"
#include "dom/node.h"

#include <optional>
#include <string>
#include <vector>

namespace dom {

// https://dom.spec.whatwg.org/#concept-attribute: kept in its element's list, not as a node. The spec's Attr objects
// come with JS, made when a script asks for one.
struct Attribute {
    Namespace namespaceUri = Namespace::none;
    std::optional<LocalName> prefix = std::nullopt;
    LocalName localName{};
    std::u16string value = {};
};

// https://dom.spec.whatwg.org/#interface-element. Its namespace prefix is always null from the parser; it comes with
// createElementNS.
class Element final : public Node {
public:
    static constexpr NodeType classType = NodeType::element;

    Element(CreationKey, Document& owner, Namespace namespaceUri, LocalName localName)
        : Node(classType, owner), elementNamespace(namespaceUri), name(localName) {}

    Namespace namespaceUri() const {
        return elementNamespace;
    }
    LocalName localName() const {
        return name;
    }
    bool is(Namespace namespaceUri, LocalName localName) const {
        return elementNamespace == namespaceUri && name == localName;
    }

    const std::vector<Attribute>& attributes() const {
        return attributeList;
    }

    // https://dom.spec.whatwg.org/#concept-element-attributes-get-by-namespace: null when there is none.
    const Attribute* findAttribute(Namespace namespaceUri, LocalName localName) const;

    // https://dom.spec.whatwg.org/#concept-element-attributes-append; handling the change (step 1) comes with
    // attributes that react to it. The parser appends each attribute name once, the tokenizer having dropped repeats.
    void appendAttribute(Attribute attribute);

private:
    Namespace elementNamespace;
    LocalName name;
    std::vector<Attribute> attributeList;
};

} // namespace dom
