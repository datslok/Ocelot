#include "html/view_source.h"

#include "dom/node.h"

#include <utility>

namespace html {

namespace {

dom::Element& appendElement(dom::LocalName name, dom::Node& parent) {
    dom::Element& element = parent.nodeDocument().createElement(dom::Namespace::html, name);
    dom::append(element, parent);
    return element;
}

} // namespace

void buildSourceDocument(std::u16string source, dom::Document& document) {
    using dom::LocalName;
    dom::Element& root = appendElement(LocalName::html, document);
    appendElement(LocalName::head, root);
    dom::Element& pre = appendElement(LocalName::pre, appendElement(LocalName::body, root));
    // The parser never makes an empty text node, and an empty file's source is nothing to show.
    if (!source.empty()) {
        dom::append(document.createText(std::move(source)), pre);
    }
}

} // namespace html
