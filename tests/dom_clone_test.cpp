#include "test.h"

#include "dom/clone.h"
#include "dom/document.h"
#include "dom/tree_printer.h"

#include <functional>
#include <stdexcept>

// https://dom.spec.whatwg.org/#concept-node-clone: a copy of each kind of node, alone or with its subtree, into its
// own document or another, and a template's contents copied by its cloning steps.

namespace {

dom::Element& appendElement(dom::Node& parent, dom::LocalName name) {
    dom::Element& element = parent.nodeDocument().createElement(dom::Namespace::html, name);
    dom::append(element, parent);
    return element;
}

bool throwsLogicError(const std::function<void()>& action) {
    try {
        action();
    } catch (const std::logic_error&) {
        return true;
    }
    return false;
}

} // namespace

TEST(domCloneCopiesASubtreeOrOneNode) {
    dom::Document document;
    dom::Element& body = appendElement(document, dom::LocalName::body);
    dom::Element& paragraph = appendElement(body, dom::LocalName::p);
    paragraph.appendAttribute({.localName = dom::LocalName::id, .value = u"a"});
    paragraph.appendAttribute(
        {.namespaceUri = dom::Namespace::xlink, .localName = dom::LocalName::href, .value = u"b"});
    dom::append(document.createText(u"x"), paragraph);
    dom::append(document.createComment(u"c"), appendElement(paragraph, dom::LocalName::b));
    dom::append(document.createProcessingInstruction(u"t", u"d"), paragraph);

    dom::Node& deep = dom::clone(paragraph, document, true);
    CHECK(&deep != &paragraph);
    CHECK(deep.parent() == nullptr);
    CHECK(&deep.nodeDocument() == &document);
    dom::Element& holder = appendElement(document, dom::LocalName::div);
    dom::append(deep, holder);
    CHECK_EQUAL(dom::printTree(holder), dom::printTree(body));

    dom::Node& shallow = dom::clone(paragraph, document, false);
    CHECK(shallow.firstChild() == nullptr);
    CHECK(shallow.as<dom::Element>()->attributes().size() == 2);
    // The original is untouched.
    CHECK_EQUAL(dom::printTree(body),
                "| <p>\n|   id=\"a\"\n|   xlink href=\"b\"\n|   \"x\"\n|   <b>\n|     <!-- c -->\n|   <?t d?>\n");
}

TEST(domCloneCopiesADoctype) {
    dom::Document document;
    dom::Node& copy = dom::clone(document.createDocumentType(u"html", u"p", u"s"), document, false);
    REQUIRE(copy.as<dom::DocumentType>() != nullptr);
    CHECK(copy.as<dom::DocumentType>()->publicId() == u"p");
    CHECK(copy.as<dom::DocumentType>()->systemId() == u"s");
}

// Step 4: with a parent, the copy is appended to it, and so is each copy below it.
TEST(domCloneAppendsToTheParentGiven) {
    dom::Document document;
    dom::Element& source = appendElement(document, dom::LocalName::div);
    appendElement(source, dom::LocalName::span);
    dom::DocumentFragment& fragment = document.createDocumentFragment();
    dom::Node& copy = dom::clone(source, document, true, &fragment);
    CHECK(copy.parent() == &fragment);
    CHECK_EQUAL(dom::printTree(fragment), "| <div>\n|   <span>\n");
}

// A copy for another document gets its names from that document's table, so an id only one of them knows reads the
// same name there.
TEST(domCloneIntoAnotherDocument) {
    dom::Document document;
    dom::Document other;
    dom::Element& source = document.createElement(dom::Namespace::html, document.localNames().intern(u"my-widget"));
    source.appendAttribute({.localName = document.localNames().intern(u"data-made-up"), .value = u"1"});
    dom::append(document.createText(u"x"), source);
    dom::Node& copy = dom::clone(source, other, true, &other);
    CHECK(&copy.nodeDocument() == &other);
    CHECK(&copy.firstChild()->nodeDocument() == &other);
    CHECK_EQUAL(dom::printTree(other), "| <my-widget>\n|   data-made-up=\"1\"\n|   \"x\"\n");
}

// https://html.spec.whatwg.org/multipage/scripting.html#the-template-element: a template's cloning steps copy its
// contents into the copy's own contents, with the subtree only.
TEST(domCloneCopiesATemplatesContents) {
    dom::Document document;
    dom::Element& source = document.createElement(dom::Namespace::html, dom::LocalName::template_);
    dom::DocumentFragment& contents = *document.templateContents(source);
    appendElement(appendElement(contents, dom::LocalName::div), dom::LocalName::b);

    dom::Element& deep = *dom::clone(source, document, true).as<dom::Element>();
    dom::DocumentFragment& copied = *document.templateContents(deep);
    CHECK(&copied != &contents);
    CHECK(&copied.nodeDocument() == &contents.nodeDocument());
    CHECK_EQUAL(dom::printTree(copied), "| <div>\n|   <b>\n");
    CHECK(contents.firstChild() != copied.firstChild());

    dom::Element& shallow = *dom::clone(source, document, false).as<dom::Element>();
    CHECK(document.templateContents(shallow)->firstChild() == nullptr);
}

// Step 1 asserts no document is cloned into another; copying a document itself comes with JS's cloneNode.
TEST(domCloneRefusesADocument) {
    dom::Document document;
    CHECK(throwsLogicError([&] { dom::clone(document, document, false); }));
}
