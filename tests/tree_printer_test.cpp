#include "test.h"

#include "dom/document.h"
#include "dom/tree_printer.h"

#include <string>

// The tree printed as html5lib's tree construction tests write it, which the tree builder's tests compare against.
// Expected trees are raw strings, so they read as the tests' .dat files do.

namespace {

dom::Element& appendElement(dom::Node& parent, dom::LocalName name,
                            dom::Namespace namespaceUri = dom::Namespace::html) {
    dom::Element& element = parent.nodeDocument().createElement(namespaceUri, name);
    dom::append(element, parent);
    return element;
}

} // namespace

TEST(treePrinterWritesEachKindOfNodeAtItsDepth) {
    dom::Document document;
    dom::append(document.createDocumentType(u"html", u"", u""), document);
    dom::Element& body = appendElement(appendElement(document, dom::LocalName::html), dom::LocalName::body);
    body.appendAttribute({.localName = dom::LocalName::id, .value = u"a"});
    dom::append(document.createText(u"Hi"), body);
    dom::append(document.createComment(u" c "), body);
    dom::append(document.createProcessingInstruction(u"x", u"y"), body);
    const std::string expected = R"(| <!DOCTYPE html>
| <html>
|   <body>
|     id="a"
|     "Hi"
|     <!--  c  -->
|     <?x y?>
)";
    CHECK_EQUAL(dom::printTree(document), expected);
}

TEST(treePrinterWritesForeignNamesAndSortsAttributes) {
    dom::Document document;
    dom::Element& svg = appendElement(document, dom::LocalName::svg, dom::Namespace::svg);
    svg.appendAttribute({.namespaceUri = dom::Namespace::xmlns, .localName = dom::LocalName::xlink});
    svg.appendAttribute({.namespaceUri = dom::Namespace::xml, .localName = dom::LocalName::lang});
    svg.appendAttribute({.namespaceUri = dom::Namespace::xlink, .localName = dom::LocalName::href});
    svg.appendAttribute({.localName = dom::LocalName::viewBox});
    appendElement(document, dom::LocalName::math, dom::Namespace::mathml);
    const std::string expected = R"(| <svg svg>
|   viewBox=""
|   xlink href=""
|   xml lang=""
|   xmlns xlink=""
| <math math>
)";
    CHECK_EQUAL(dom::printTree(document), expected);
}

TEST(treePrinterWritesUtf8AndUnknownNames) {
    dom::Document document;
    appendElement(document, document.localNames().intern(u"my-widget"));
    dom::append(document.createText(std::u16string{char16_t{0xE9}}), document);
    CHECK_EQUAL(dom::printTree(document), "| <my-widget>\n| \"\xC3\xA9\"\n");
}

TEST(treePrinterWritesDoctypeIdentifiersWhenEitherIsThere) {
    dom::Document document;
    dom::append(document.createDocumentType(u"html", u"p", u""), document);
    dom::append(document.createDocumentType(u"", u"", u"s"), document);
    CHECK_EQUAL(dom::printTree(document), "| <!DOCTYPE html \"p\" \"\">\n| <!DOCTYPE  \"\" \"s\">\n");
}

TEST(treePrinterClimbsBackManyLevels) {
    // From <b>, the walk climbs two levels to reach <p>; printing below <span> stays below it.
    dom::Document document;
    dom::Element& span = appendElement(appendElement(document, dom::LocalName::div), dom::LocalName::span);
    appendElement(span, dom::LocalName::b);
    appendElement(document, dom::LocalName::p);
    CHECK_EQUAL(dom::printTree(document), "| <div>\n|   <span>\n|     <b>\n| <p>\n");
    CHECK_EQUAL(dom::printTree(span), "| <b>\n");
}

// A template's contents print as "content" a level below it, then their children, before any child of its own.
TEST(treePrinterWritesATemplatesContents) {
    dom::Document document;
    dom::Element& body = appendElement(document, dom::LocalName::body);
    dom::Element& element = appendElement(body, dom::LocalName::template_);
    element.appendAttribute({.localName = dom::LocalName::id, .value = u"t"});
    dom::DocumentFragment& contents = *document.templateContents(element);
    appendElement(appendElement(contents, dom::LocalName::div), dom::LocalName::b);
    appendElement(element, dom::LocalName::span);
    appendElement(body, dom::LocalName::p);
    const std::string expected = R"(| <body>
|   <template>
|     id="t"
|     content
|       <div>
|         <b>
|     <span>
|   <p>
)";
    CHECK_EQUAL(dom::printTree(document), expected);
    CHECK_EQUAL(dom::printTree(contents), "| <div>\n|   <b>\n");
}
