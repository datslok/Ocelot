#include "test.h"

#include "dom/document.h"
#include "html/tree_builder.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// Blink's depth limit (docs/research/FRAGMENTS.md): with 513 elements open, counting the root, an element or comment
// goes to its parent's parent, so the tree stops 513 deep and the rest nest no further; text, foster parenting and
// end tags are as without the limit.

namespace {

std::u16string repeat(std::u16string_view text, std::size_t count) {
    std::u16string result;
    for (std::size_t index = 0; index < count; ++index) {
        result += text;
    }
    return result;
}

// The children of node, in order.
std::vector<dom::Node*> children(const dom::Node& node) {
    std::vector<dom::Node*> result;
    for (dom::Node* child = node.firstChild(); child != nullptr; child = child->nextSibling()) {
        result.push_back(child);
    }
    return result;
}

// The elements below top, each its parent's first child, top's first child first.
std::vector<dom::Element*> firstElementChain(const dom::Node& top) {
    std::vector<dom::Element*> chain;
    for (dom::Node* node = top.firstChild(); node != nullptr && node->as<dom::Element>() != nullptr;
         node = node->firstChild()) {
        chain.push_back(node->as<dom::Element>());
    }
    return chain;
}

dom::Element& bodyOf(const dom::Document& document) {
    return *document.firstChild()->lastChild()->as<dom::Element>();
}

// The text of node if it is a Text, else empty; node may be null, so a wrong tree fails a check rather than crashing.
std::u16string textOf(const dom::Node* node) {
    const dom::Text* text = node != nullptr ? node->as<dom::Text>() : nullptr;
    return text != nullptr ? text->data() : std::u16string();
}

// Whether node is an HTML element named localName; false for null.
bool isHtml(const dom::Node* node, dom::LocalName localName) {
    const dom::Element* element = node != nullptr ? node->as<dom::Element>() : nullptr;
    return element != nullptr && element->is(dom::Namespace::html, localName);
}

} // namespace

// html, body and 511 divs nest; each later div becomes a sibling of the deepest, a child of the 510th div. Text
// stays in the element it was written in, an end tag closes its own element, and a comment goes beside the deepest.
TEST(treeBuilderStopsNestingAt513Elements) {
    dom::Document document;
    html::parseDocument(repeat(u"<div>", 600) + u"<p>a</p>b<!--c-->", document, false);
    const std::vector<dom::Element*> chain = firstElementChain(bodyOf(document));
    REQUIRE_EQUAL(chain.size(), 511u);
    const std::vector<dom::Node*> siblings = children(*chain[509]);
    REQUIRE_EQUAL(siblings.size(), 92u);
    CHECK(siblings[0] == chain[510]);
    CHECK(isHtml(siblings[89], dom::LocalName::div));
    REQUIRE_EQUAL(children(*siblings[89]).size(), 1u);
    CHECK(textOf(siblings[89]->firstChild()) == u"b");
    CHECK(isHtml(siblings[90], dom::LocalName::p));
    CHECK(textOf(siblings[90]->firstChild()) == u"a");
    CHECK(siblings[91]->as<dom::Comment>() != nullptr);
}

// Just below the limit nothing moves: the 511th div is the deepest, and a comment goes inside it.
TEST(treeBuilderNestsUpToTheDepthLimit) {
    dom::Document document;
    html::parseDocument(repeat(u"<div>", 511) + u"<!--c-->", document, false);
    const std::vector<dom::Element*> chain = firstElementChain(bodyOf(document));
    REQUIRE_EQUAL(chain.size(), 511u);
    CHECK_EQUAL(children(*chain[509]).size(), 1u);
    CHECK(chain[510]->firstChild() != nullptr && chain[510]->firstChild()->as<dom::Comment>() != nullptr);
}

// Foster parenting is not limited: a b in a table past the limit goes before the table, in the table's parent.
TEST(treeBuilderFosterParentsPastTheDepthLimit) {
    dom::Document document;
    html::parseDocument(repeat(u"<div>", 520) + u"<table><b>", document, false);
    const std::vector<dom::Element*> chain = firstElementChain(bodyOf(document));
    REQUIRE_EQUAL(chain.size(), 511u);
    const dom::Node* table = chain[509]->lastChild();
    REQUIRE(isHtml(table, dom::LocalName::table));
    const dom::Node* b = table->previousSibling();
    CHECK(isHtml(b, dom::LocalName::b));
}

// In a fragment the root counts as one, as Blink's fragment does: 512 divs nest below the fragment.
TEST(treeBuilderLimitsAFragmentsDepth) {
    dom::Document document;
    dom::Element& context = document.createElement(dom::Namespace::html, dom::LocalName::div);
    const dom::DocumentFragment& fragment = html::parseFragment(repeat(u"<div>", 600), context, false);
    const std::vector<dom::Element*> chain = firstElementChain(fragment);
    REQUIRE_EQUAL(chain.size(), 512u);
    CHECK_EQUAL(children(*chain[510]).size(), 89u);
}

// A template is on the stack when it is inserted, and counted once: the 511th element below body still nests.
TEST(treeBuilderCountsATemplateOnceAtTheDepthLimit) {
    dom::Document document;
    html::parseDocument(repeat(u"<div>", 510) + u"<template>", document, false);
    const std::vector<dom::Element*> chain = firstElementChain(bodyOf(document));
    REQUIRE_EQUAL(chain.size(), 511u);
    CHECK(isHtml(chain[510], dom::LocalName::template_));
}

// Past the limit, what goes into a template's contents stays there: the contents have no parent to go to.
TEST(treeBuilderKeepsTemplateContentsPastTheDepthLimit) {
    dom::Document document;
    html::parseDocument(repeat(u"<div>", 520) + u"<template><p>", document, false);
    const std::vector<dom::Element*> chain = firstElementChain(bodyOf(document));
    REQUIRE_EQUAL(chain.size(), 511u);
    const dom::Node* template_ = chain[509]->lastChild();
    REQUIRE(isHtml(template_, dom::LocalName::template_));
    const dom::DocumentFragment* contents = document.templateContents(*template_->as<dom::Element>());
    CHECK(isHtml(contents->firstChild(), dom::LocalName::p));
}
