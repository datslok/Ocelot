#include "test.h"

#include "dom/document.h"
#include "html/active_formatting_elements.h"

#include <vector>

// The list of active formatting elements on its own: Noah's Ark, markers, clearing. The tree builder's use of it is
// covered by tests/tree_builder_test.cpp and WPT's tests.

namespace {

using dom::LocalName;
using dom::Namespace;
using html::ActiveFormattingElements;
using html::Attribute;

dom::Element& element(dom::Document& document, LocalName localName) {
    return document.createElement(Namespace::html, localName);
}

// The list's elements, oldest first, a marker as null.
std::vector<const dom::Element*> elements(const ActiveFormattingElements& list) {
    std::vector<const dom::Element*> result;
    for (std::size_t index = 0; index < list.size(); ++index) {
        result.push_back(list.at(index).element);
    }
    return result;
}

} // namespace

TEST(activeFormattingElementsKeepThreeOfAFamily) {
    dom::Document document;
    ActiveFormattingElements list;
    dom::Element& first = element(document, LocalName::b);
    dom::Element& second = element(document, LocalName::b);
    dom::Element& third = element(document, LocalName::b);
    dom::Element& fourth = element(document, LocalName::b);
    list.push(first, {});
    list.push(second, {});
    list.push(third, {});
    CHECK_EQUAL(list.size(), 3u);
    list.push(fourth, {});
    CHECK((elements(list) == std::vector<const dom::Element*>{&second, &third, &fourth}));
}

// Only the same name and the same attributes, in any order, make a family.
TEST(activeFormattingElementsCompareNamesAndAttributes) {
    dom::Document document;
    ActiveFormattingElements list;
    const std::vector<Attribute> attributes{{.name = u"id", .value = u"x"}, {.name = u"class", .value = u"y"}};
    const std::vector<Attribute> reordered{{.name = u"class", .value = u"y"}, {.name = u"id", .value = u"x"}};
    const std::vector<Attribute> otherValue{{.name = u"class", .value = u"y"}, {.name = u"id", .value = u"z"}};
    dom::Element& first = element(document, LocalName::b);
    list.push(first, attributes);
    list.push(element(document, LocalName::b), reordered);
    dom::Element& otherFamily = element(document, LocalName::b);
    list.push(otherFamily, otherValue);
    dom::Element& otherName = element(document, LocalName::i);
    list.push(otherName, attributes);
    dom::Element& fewer = element(document, LocalName::b);
    list.push(fewer, {});
    list.push(element(document, LocalName::b), reordered);
    CHECK_EQUAL(list.size(), 6u);
    list.push(element(document, LocalName::b), attributes);
    CHECK_EQUAL(list.size(), 6u);
    CHECK(!list.contains(first));
    CHECK(list.contains(otherFamily));
    CHECK(list.contains(otherName));
    CHECK(list.contains(fewer));
}

// The token's attributes are kept, for reconstructing to copy.
TEST(activeFormattingElementsKeepTheTokensAttributes) {
    dom::Document document;
    ActiveFormattingElements list;
    const std::vector<Attribute> attributes{{.name = u"id", .value = u"x"}};
    list.push(element(document, LocalName::b), attributes);
    CHECK(list.at(0).attributes == attributes);
}

// Families are counted after the last marker only.
TEST(activeFormattingElementsCountFamiliesAfterTheLastMarker) {
    dom::Document document;
    ActiveFormattingElements list;
    for (int count = 0; count < 3; ++count) {
        list.push(element(document, LocalName::b), {});
    }
    list.pushMarker();
    list.push(element(document, LocalName::b), {});
    CHECK_EQUAL(list.size(), 5u);
    CHECK(list.at(3).isMarker());
}

TEST(activeFormattingElementsClearToTheLastMarker) {
    dom::Document document;
    ActiveFormattingElements list;
    dom::Element& outside = element(document, LocalName::b);
    list.push(outside, {});
    list.pushMarker();
    list.push(element(document, LocalName::i), {});
    list.pushMarker();
    list.push(element(document, LocalName::u), {});
    list.push(element(document, LocalName::s), {});
    list.clearToLastMarker();
    CHECK_EQUAL(list.size(), 3u);
    list.clearToLastMarker();
    CHECK((elements(list) == std::vector<const dom::Element*>{&outside}));
    list.clearToLastMarker();
    CHECK(list.empty());
}

TEST(activeFormattingElementsRemoveAndReplace) {
    dom::Document document;
    ActiveFormattingElements list;
    dom::Element& bold = element(document, LocalName::b);
    dom::Element& italic = element(document, LocalName::i);
    dom::Element& copy = element(document, LocalName::i);
    list.push(bold, {});
    const std::vector<Attribute> attributes{{.name = u"id", .value = u"x"}};
    list.push(italic, attributes);
    list.replace(1, copy);
    CHECK(!list.contains(italic));
    CHECK(list.contains(copy));
    CHECK_EQUAL(list.at(1).attributes.size(), 1u);
    list.remove(bold);
    CHECK((elements(list) == std::vector<const dom::Element*>{&copy}));
}

// The newest element of a name, looking back only to the last marker.
TEST(activeFormattingElementsFindAfterTheLastMarker) {
    dom::Document document;
    ActiveFormattingElements list;
    dom::Element& older = element(document, LocalName::a);
    dom::Element& newer = element(document, LocalName::a);
    list.push(older, {});
    list.push(newer, {});
    list.push(element(document, LocalName::b), {});
    CHECK(list.findAfterLastMarker(LocalName::a) == &newer);
    CHECK(list.findAfterLastMarker(LocalName::i) == nullptr);
    list.pushMarker();
    CHECK(list.findAfterLastMarker(LocalName::a) == nullptr);
}
