#include "dom/document.h"

namespace dom {

Element& Document::createElement(Namespace namespaceUri, LocalName localName) {
    Element& element = elements.make(CreationKey(), *this, namespaceUri, localName);
    // https://html.spec.whatwg.org/multipage/scripting.html#template-contents: "when a template element is created",
    // its contents are established, steps 1 to 3.
    if (element.is(Namespace::html, LocalName::template_)) {
        Document& owner = appropriateTemplateContentsOwnerDocument();
        templateContentsByHost.emplace(&element, &owner.fragments.make(CreationKey(), owner, &element));
    }
    return element;
}

DocumentFragment* Document::templateContents(const Element& element) const {
    const auto found = templateContentsByHost.find(&element);
    return found != templateContentsByHost.end() ? found->second.get() : nullptr;
}

const OptionState* Document::findOptionState(const Element& option) const {
    const auto found = optionStates.find(&option);
    return found != optionStates.end() ? &found->second : nullptr;
}

const SelectedcontentState* Document::findSelectedcontentState(const Element& selectedcontent) const {
    const auto found = selectedcontentStates.find(&selectedcontent);
    return found != selectedcontentStates.end() ? &found->second : nullptr;
}

Document& Document::appropriateTemplateContentsOwnerDocument() {
    // Step 1: the inert document was "created by this algorithm", so it is its own owner. Its browsing context and
    // realm come with navigation and JS, and with no XML documents yet every document is an HTML one.
    if (inert) {
        return *this;
    }
    // Step 1.1. Not std::make_unique: the constructor is private.
    if (inertTemplateDocument == nullptr) {
        inertTemplateDocument = std::unique_ptr<Document>(new Document(CreationKey(), *this, true));
    }
    // Steps 1.2 and 2.
    return *inertTemplateDocument;
}

} // namespace dom
