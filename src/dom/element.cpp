#include "dom/element.h"

#include "dom/element_steps.h"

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
    // Steps 1 to 3; the attribute's element and node document are its list's.
    attributeList.push_back(std::move(attribute));
    // Step 4, handling the change (https://dom.spec.whatwg.org/#handle-attribute-changes): of its steps, only step 3's
    // attribute change steps, since mutation records and custom elements come with JS. No step built changes the
    // element's attributes, so the value is passed where it lies, not copied.
    const Attribute& appended = attributeList.back();
    runAttributeChangeSteps(*this, appended.localName, nullptr, &appended.value);
}

} // namespace dom
