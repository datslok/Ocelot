#include "dom/element_steps.h"

#include "dom/option_element.h"
#include "dom/selectedcontent_element.h"

namespace dom {

namespace {

// The node as an HTML element with this local name, else null.
Element* asHtml(Node& node, LocalName localName) {
    Element* element = node.as<Element>();
    return element != nullptr && element->is(Namespace::html, localName) ? element : nullptr;
}

} // namespace

void runInsertionSteps(Node& inserted) {
    if (Element* option = asHtml(inserted, LocalName::option)) {
        optionInsertionSteps(*option);
    } else if (Element* selectedcontent = asHtml(inserted, LocalName::selectedcontent)) {
        selectedcontentInsertionSteps(*selectedcontent);
    }
}

bool hasPostConnectionSteps(const Node& node) {
    const Element* element = node.as<Element>();
    return element != nullptr && (element->is(Namespace::html, LocalName::option) ||
                                  element->is(Namespace::html, LocalName::selectedcontent));
}

void runPostConnectionSteps(Node& connected) {
    if (Element* option = asHtml(connected, LocalName::option)) {
        optionPostConnectionSteps(*option);
    } else if (Element* selectedcontent = asHtml(connected, LocalName::selectedcontent)) {
        selectedcontentPostConnectionSteps(*selectedcontent);
    }
}

void runRemovingSteps(Node& removed) {
    if (Element* option = asHtml(removed, LocalName::option)) {
        optionRemovingSteps(*option);
    } else if (Element* selectedcontent = asHtml(removed, LocalName::selectedcontent)) {
        selectedcontentRemovingSteps(*selectedcontent);
    }
}

void runAttributeChangeSteps(Element& element, LocalName localName, const std::u16string* oldValue,
                             const std::u16string* value) {
    if (element.is(Namespace::html, LocalName::option)) {
        optionAttributeChangeSteps(element, localName, oldValue, value);
    }
}

void runChildrenParsedSteps(Element& element) {
    if (element.is(Namespace::html, LocalName::option)) {
        optionChildrenParsedSteps(element);
    }
}

} // namespace dom
