#include "dom/element.h"

#include <utility>

namespace dom {

const Attribute* Element::findAttribute(Namespace namespaceUri, LocalName localName) const {
    for (const Attribute& attribute : attributeList) {
        if (attribute.namespaceUri == namespaceUri && attribute.localName == localName) {
            return &attribute;
        }
    }
    return nullptr;
}

void Element::appendAttribute(Attribute attribute) {
    attributeList.push_back(std::move(attribute));
}

} // namespace dom
