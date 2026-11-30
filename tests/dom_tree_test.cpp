#include "test.h"

#include "dom/document.h"

#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>

// The tree's links and the DOM's insert and remove, the parts the parser uses; nodes made and freed by their document.

namespace {

dom::Element& div(dom::Document& document) {
    return document.createElement(dom::Namespace::html, dom::LocalName::div);
}

dom::Text& appendText(dom::Node& parent, std::u16string_view data) {
    dom::Text& text = parent.nodeDocument().createText(std::u16string(data));
    dom::append(text, parent);
    return text;
}

// A child's one letter: its text's first, or ? for any other node.
char letter(const dom::Node& child) {
    const dom::Text* text = child.as<dom::Text>();
    return text != nullptr && !text->data().empty() ? static_cast<char>(text->data()[0]) : '?';
}

// The children's one-letter texts in order, so a test states a child list as "abc". Read forwards, then checked
// backwards from the last child and against each child's parent: "broken links" when they disagree.
std::string childTexts(const dom::Node& parent) {
    std::string forwards;
    for (const dom::Node* child = parent.firstChild(); child != nullptr; child = child->nextSibling()) {
        forwards += letter(*child);
    }
    std::string backwards;
    for (const dom::Node* child = parent.lastChild(); child != nullptr; child = child->previousSibling()) {
        if (child->parent() != &parent) {
            return "broken links";
        }
        backwards.insert(backwards.begin(), letter(*child));
    }
    return forwards == backwards ? forwards : "broken links";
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

TEST(domAppendAndInsertBefore) {
    dom::Document document;
    dom::Element& parent = div(document);
    dom::Text& d = appendText(parent, u"d");
    dom::insert(document.createText(u"a"), parent, &d);
    dom::insert(document.createText(u"c"), parent, &d);
    dom::insert(document.createText(u"b"), parent, d.previousSibling());
    appendText(parent, u"e");
    CHECK_EQUAL(childTexts(parent), "abcde");
}

TEST(domRemoveFromEachPlace) {
    dom::Document document;
    dom::Element& parent = div(document);
    dom::Text& a = appendText(parent, u"a");
    dom::Text& b = appendText(parent, u"b");
    dom::Text& c = appendText(parent, u"c");
    dom::Text& d = appendText(parent, u"d");
    dom::remove(b);
    CHECK_EQUAL(childTexts(parent), "acd");
    dom::remove(a);
    CHECK_EQUAL(childTexts(parent), "cd");
    dom::remove(d);
    CHECK_EQUAL(childTexts(parent), "c");
    dom::remove(c);
    CHECK_EQUAL(childTexts(parent), "");
    CHECK(b.parent() == nullptr && b.previousSibling() == nullptr && b.nextSibling() == nullptr);
}

TEST(domRemoveKeepsTheNodesChildren) {
    dom::Document document;
    dom::Element& outer = div(document);
    dom::Element& inner = div(document);
    dom::append(inner, outer);
    appendText(inner, u"x");
    dom::remove(inner);
    CHECK_EQUAL(childTexts(inner), "x");
}

TEST(domInsertMovesANode) {
    // The adoption agency's moves: adopt's step 2 removes the node from where it was.
    dom::Document document;
    dom::Element& from = div(document);
    dom::Element& to = div(document);
    dom::Text& a = appendText(from, u"a");
    appendText(from, u"b");
    dom::Text& c = appendText(from, u"c");
    dom::insert(c, from, &a);
    CHECK_EQUAL(childTexts(from), "cab");
    dom::append(a, to);
    CHECK_EQUAL(childTexts(from), "cb");
    CHECK_EQUAL(childTexts(to), "a");
}

TEST(domRefusesWhatItsStepsCannotDo) {
    dom::Document document;
    dom::Document other;
    dom::Element& parent = div(document);
    dom::Text& text = document.createText(u"a");
    CHECK(throwsLogicError([&] { dom::insert(text, parent, &div(document)); }));
    CHECK(throwsLogicError([&] { dom::remove(text); }));
    CHECK(throwsLogicError([&] { dom::append(other.createText(u"b"), parent); }));
    CHECK(throwsLogicError([&] { dom::append(document.createDocumentFragment(), parent); }));
    dom::append(text, parent);
    CHECK(throwsLogicError([&] { dom::insert(text, parent, &text); }));
    CHECK_EQUAL(childTexts(parent), "a");
}

TEST(domNodesAreTheirOwnTypeOnly) {
    dom::Document document;
    dom::Element& svg = document.createElement(dom::Namespace::svg, dom::LocalName::svg);
    CHECK(svg.as<dom::Element>() == &svg);
    CHECK(svg.as<dom::Text>() == nullptr);
    CHECK(svg.is(dom::Namespace::svg, dom::LocalName::svg));
    CHECK(!svg.is(dom::Namespace::html, dom::LocalName::svg));
    CHECK(&svg.nodeDocument() == &document);
}

TEST(domAttributesAreFoundByNamespaceAndName) {
    dom::Document document;
    dom::Element& link = div(document);
    link.appendAttribute({.localName = dom::LocalName::href, .value = u"plain"});
    link.appendAttribute({.namespaceUri = dom::Namespace::xlink, .localName = dom::LocalName::href, .value = u"x"});
    REQUIRE(link.findAttribute(dom::Namespace::xlink, dom::LocalName::href) != nullptr);
    CHECK(link.findAttribute(dom::Namespace::xlink, dom::LocalName::href)->value == u"x");
    CHECK(link.findAttribute(dom::Namespace::none, dom::LocalName::id) == nullptr);
}

TEST(domTextGrowsByAppendData) {
    dom::Document document;
    dom::Text& text = document.createText(u"ab");
    text.appendData(u"cd");
    CHECK(text.data() == u"abcd");
}

TEST(domDocumentFreesADeepTreeWithoutRecursion) {
    // 100,000 levels, far past the parser's 512: freeing by walking the tree would overflow the stack.
    dom::Document document;
    dom::Node* parent = &document;
    for (int depth = 0; depth < 100'000; ++depth) {
        dom::Element& child = div(document);
        dom::append(child, *parent);
        parent = &child;
    }
}
