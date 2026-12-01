#include "html/view_source.h"

#include "dom/element.h"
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
    document.setViewSource();
    dom::Element& root = appendElement(LocalName::html, document);
    // <meta name="color-scheme" content="light dark">: the page is the browser's own, so it follows the user's scheme
    // where a page declaring none stays light, as Chromium's and Ladybird's source views declare.
    dom::Element& meta = appendElement(LocalName::meta, appendElement(LocalName::head, root));
    meta.appendAttribute({.localName = LocalName::name, .value = u"color-scheme"});
    meta.appendAttribute({.localName = LocalName::content, .value = u"light dark"});
    dom::Element& pre = appendElement(LocalName::pre, appendElement(LocalName::body, root));
    // The parser never makes an empty text node, and an empty file's source is nothing to show.
    if (!source.empty()) {
        dom::append(document.createText(std::move(source)), pre);
    }
}

} // namespace html
