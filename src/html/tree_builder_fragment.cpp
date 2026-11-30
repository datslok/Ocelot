#include "html/tree_builder.h"

#include "html/element_categories.h"

#include <memory>

// Fragment parsing: markup parsed as an element's children, as innerHTML will (docs/research/FRAGMENTS.md). The
// spec's fragment cases are in the modes, each where its rule is.

namespace html {

using dom::LocalName;

namespace {

// Step 11's switch on the context element: an HTML element, as everywhere the spec names an element alone.
State tokenizerStateFor(const dom::Element& context, bool scripting) {
    if (context.namespaceUri() != dom::Namespace::html) {
        return State::data;
    }
    switch (context.localName()) {
    case LocalName::title:
    case LocalName::textarea:
        return State::rcdata;
    case LocalName::style:
    case LocalName::xmp:
    case LocalName::iframe:
    case LocalName::noembed:
    case LocalName::noframes:
        return State::rawtext;
    case LocalName::script:
        return State::scriptData;
    case LocalName::noscript:
        return scripting ? State::rawtext : State::data;
    case LocalName::plaintext:
        return State::plaintext;
    default:
        return State::data;
    }
}

// Step 19: "the nearest node to contextElement that is a form element (going straight up the ancestor chain, and
// including the element itself".
dom::Element* nearestForm(dom::Element& context) {
    for (dom::Node* node = &context; node != nullptr; node = node->parent()) {
        dom::Element* element = node->as<dom::Element>();
        if (element != nullptr && isHtml(*element, LocalName::form)) {
            return element;
        }
    }
    return nullptr;
}

} // namespace

// Steps 1 and 2 are parseFragment's (the context is the target); 7 to 10 (shadow roots, the sanitizer, the script
// target, scripting) are the constructor's or wait for JS and the shadow DOM.
void TreeBuilder::initializeFragmentParser(dom::Element& context, dom::DocumentFragment& fragment) {
    // Steps 3 and 4: quirks and limited-quirks are copied; no-quirks is the new document's own mode.
    document.setMode(context.nodeDocument().mode());
    // Step 6.
    fragmentContextElement = &context;
    // Step 11.
    tokenizer.switchTo(tokenizerStateFor(context, scripting));
    // Steps 12 to 14.
    dom::Element& root = document.createElement(dom::Namespace::html, LocalName::html);
    dom::append(root, document);
    openElements.push(root);
    // Step 15.
    insertionTargetRedirection = Redirection{.from = &root, .to = {.parent = &fragment, .referenceChild = nullptr}};
    // Step 16.
    if (isHtml(context, LocalName::template_)) {
        templateInsertionModes.push_back(InsertionMode::inTemplate);
    }
    // Step 17: the context element itself answers for its start tag token, its attributes being the token's.
    // Step 18.
    resetInsertionModeAppropriately();
    // Step 19.
    formElement = nearestForm(context);
}

dom::DocumentFragment& parseFragment(std::u16string_view text, dom::Element& context, bool scripting) {
    dom::Document& contextDocument = context.nodeDocument();
    // Step 1: the temporary document, interning names where the fragment's elements are made.
    const std::unique_ptr<dom::Document> document = contextDocument.createDocumentSharingNames();
    // Step 2.
    dom::DocumentFragment& fragment = contextDocument.createDocumentFragment();
    // Step 3.
    TreeBuilder builder(*document, scripting);
    builder.initializeFragmentParser(context, fragment);
    // Steps 4 and 5.
    builder.appendInput(text);
    builder.closeInput();
    builder.run();
    // Step 6: every node was made in the fragment's document, so there is nothing to adopt. No microtask checkpoint, as
    // the spec has none here: innerHTML runs inside a script, and the task running it ends with one (phase 7).
    return fragment;
}

} // namespace html
