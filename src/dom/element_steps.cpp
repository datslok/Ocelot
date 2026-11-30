#include "dom/element_steps.h"

#include "dom/option_element.h"

namespace dom {

void runInsertionSteps(Node& inserted) {
    Element* element = inserted.as<Element>();
    if (element != nullptr && element->is(Namespace::html, LocalName::option)) {
        optionInsertionSteps(*element);
    }
}

void runRemovingSteps(Node& removed) {
    Element* element = removed.as<Element>();
    if (element != nullptr && element->is(Namespace::html, LocalName::option)) {
        optionRemovingSteps(*element);
    }
}

void runAttributeChangeSteps(Element& element, LocalName localName, const std::u16string* oldValue,
                             const std::u16string* value) {
    if (element.is(Namespace::html, LocalName::option)) {
        optionAttributeChangeSteps(element, localName, oldValue, value);
    }
}

} // namespace dom
