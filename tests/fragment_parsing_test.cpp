#include "test.h"

#include "dom/document.h"
#include "dom/tree_printer.h"
#include "html/tree_builder.h"

#include <string>
#include <string_view>

// Fragment parsing (html::parseFragment), one rule each; WPT's fragment tests (tests/wpt_tree_test.cpp) cover the
// combinations. Expected trees are the fragment's children in the tests' format.

namespace {

struct Context {
    std::u16string_view localName;
    dom::Namespace namespaceUri = dom::Namespace::html;
    dom::DocumentMode mode = dom::DocumentMode::noQuirks;
    bool scripting = false;
};

// text parsed as the children of a new element named by context, alone in its document.
std::string fragment(std::u16string_view text, const Context& context) {
    dom::Document document;
    document.setMode(context.mode);
    dom::Element& element =
        document.createElement(context.namespaceUri, document.localNames().intern(context.localName));
    return dom::printTree(html::parseFragment(text, element, context.scripting));
}

} // namespace

// The children go into a new fragment of the context's document, the context left empty; an unknown name is interned
// where the fragment's elements are made.
TEST(fragmentParsingPutsTheChildrenInAFragment) {
    dom::Document document;
    dom::Element& context = document.createElement(dom::Namespace::html, dom::LocalName::div);
    const dom::DocumentFragment& result = html::parseFragment(u"a<b>c</b><foo>", context, false);
    CHECK(&result.nodeDocument() == &document);
    CHECK(context.firstChild() == nullptr);
    CHECK_EQUAL(dom::printTree(result), R"(| "a"
| <b>
|   "c"
| <foo>
)");
}

// The context picks the tokenizer's state: RCDATA, RAWTEXT, script data, PLAINTEXT, and noscript's by the scripting
// flag; no end tag ends them. An element of another namespace leaves the data state.
TEST(fragmentParsingStartsTheTokenizerByTheContext) {
    CHECK_EQUAL(fragment(u"<b>&amp;</title>", {.localName = u"title"}), "| \"<b>&</title>\"\n");
    CHECK_EQUAL(fragment(u"<b>&amp;</textarea>", {.localName = u"textarea"}), "| \"<b>&</textarea>\"\n");
    CHECK_EQUAL(fragment(u"<b>&amp;</style>", {.localName = u"style"}), "| \"<b>&amp;</style>\"\n");
    CHECK_EQUAL(fragment(u"<b>&amp;</xmp>", {.localName = u"xmp"}), "| \"<b>&amp;</xmp>\"\n");
    CHECK_EQUAL(fragment(u"<b>&amp;</iframe>", {.localName = u"iframe"}), "| \"<b>&amp;</iframe>\"\n");
    CHECK_EQUAL(fragment(u"<b>&amp;</noembed>", {.localName = u"noembed"}), "| \"<b>&amp;</noembed>\"\n");
    CHECK_EQUAL(fragment(u"<b>&amp;</noframes>", {.localName = u"noframes"}), "| \"<b>&amp;</noframes>\"\n");
    CHECK_EQUAL(fragment(u"<!--<script>a</script>--></script>", {.localName = u"script"}),
                "| \"<!--<script>a</script>--></script>\"\n");
    CHECK_EQUAL(fragment(u"<b></plaintext>", {.localName = u"plaintext"}), "| \"<b></plaintext>\"\n");
    CHECK_EQUAL(fragment(u"<b>", {.localName = u"noscript", .scripting = true}), "| \"<b>\"\n");
    CHECK_EQUAL(fragment(u"<b>", {.localName = u"noscript"}), "| <b>\n");
    CHECK_EQUAL(fragment(u"<b>&amp;", {.localName = u"title", .namespaceUri = dom::Namespace::svg}), R"(| <b>
|   "&"
)");
}

// Resetting the insertion mode starts from the context element: a cell's, a row's, a table body's, a table's, a
// column group's, a frameset's, a template's, html's (before head) and head's (in body, as the last node).
TEST(fragmentParsingStartsInTheContextsMode) {
    CHECK_EQUAL(fragment(u"<td>a", {.localName = u"td"}), "| \"a\"\n");
    CHECK_EQUAL(fragment(u"<td>a", {.localName = u"tr"}), R"(| <td>
|   "a"
)");
    CHECK_EQUAL(fragment(u"<tr><td>a", {.localName = u"tbody"}), R"(| <tr>
|   <td>
|     "a"
)");
    CHECK_EQUAL(fragment(u"<td>a", {.localName = u"table"}), R"(| <tbody>
|   <tr>
|     <td>
|       "a"
)");
    CHECK_EQUAL(fragment(u"<col>a", {.localName = u"colgroup"}), "| <col>\n");
    CHECK_EQUAL(fragment(u"<frame>a", {.localName = u"frameset"}), "| <frame>\n");
    CHECK_EQUAL(fragment(u"<td>a", {.localName = u"template"}), R"(| <td>
|   "a"
)");
    CHECK_EQUAL(fragment(u"a", {.localName = u"html"}), R"(| <head>
| <body>
|   "a"
)");
    CHECK_EQUAL(fragment(u"<title>a</title><p>", {.localName = u"head"}), R"(| <title>
|   "a"
| <p>
)");
}

// While the stack holds only the root, the adjusted current node is the context: an SVG context makes SVG elements
// and allows CDATA, a MathML one MathML elements; an integration point context makes HTML ones.
TEST(fragmentParsingAdjustsTheCurrentNodeToTheContext) {
    CHECK_EQUAL(fragment(u"<path/><![CDATA[x]]>", {.localName = u"svg", .namespaceUri = dom::Namespace::svg}),
                R"(| <svg path>
| "x"
)");
    CHECK_EQUAL(fragment(u"<mi>", {.localName = u"math", .namespaceUri = dom::Namespace::mathml}), "| <math mi>\n");
    CHECK_EQUAL(fragment(u"<foo>", {.localName = u"foreignObject", .namespaceUri = dom::Namespace::svg}), "| <foo>\n");
    CHECK_EQUAL(fragment(u"<foo>", {.localName = u"mi", .namespaceUri = dom::Namespace::mathml}), "| <foo>\n");
}

// The context's attributes stand for its start tag's: annotation-xml with an HTML encoding is an integration point.
TEST(fragmentParsingReadsTheContextsAttributes) {
    dom::Document document;
    dom::Element& context = document.createElement(dom::Namespace::mathml, dom::LocalName::annotationXml);
    CHECK_EQUAL(dom::printTree(html::parseFragment(u"<foo>", context, false)), "| <math foo>\n");
    context.appendAttribute({.localName = dom::LocalName::encoding, .value = u"text/html"});
    CHECK_EQUAL(dom::printTree(html::parseFragment(u"<foo>", context, false)), "| <foo>\n");
}

// The form element pointer is the nearest form at or above the context, so a form start tag is ignored under one;
// a template context parses template contents, where the pointer is not looked at.
TEST(fragmentParsingTakesTheFormPointerFromTheContext) {
    dom::Document document;
    dom::Element& form = document.createElement(dom::Namespace::html, dom::LocalName::form);
    dom::Element& div = document.createElement(dom::Namespace::html, dom::LocalName::div);
    dom::Element& lone = document.createElement(dom::Namespace::html, dom::LocalName::div);
    dom::Element& template_ = document.createElement(dom::Namespace::html, dom::LocalName::template_);
    dom::append(div, form);
    dom::append(template_, form);
    CHECK_EQUAL(dom::printTree(html::parseFragment(u"<form><input>", div, false)), "| <input>\n");
    CHECK_EQUAL(dom::printTree(html::parseFragment(u"<form><input>", form, false)), "| <input>\n");
    CHECK_EQUAL(dom::printTree(html::parseFragment(u"<form><input>", lone, false)), R"(| <form>
|   <input>
)");
    CHECK_EQUAL(dom::printTree(html::parseFragment(u"<form><input>", template_, false)), R"(| <form>
|   <input>
)");
}

// The context document's quirks mode is copied: in quirks mode a table does not close a p.
TEST(fragmentParsingCopiesTheQuirksMode) {
    CHECK_EQUAL(fragment(u"<p><table>", {.localName = u"body", .mode = dom::DocumentMode::quirks}), R"(| <p>
|   <table>
)");
    CHECK_EQUAL(fragment(u"<p><table>", {.localName = u"body"}), R"(| <p>
| <table>
)");
}

// In a select context, input and select start tags are ignored.
TEST(fragmentParsingIgnoresInputAndSelectInASelect) {
    CHECK_EQUAL(fragment(u"<input><select>a", {.localName = u"select"}), "| \"a\"\n");
}

// After body, </html> is ignored, so a comment after it goes to the root and so to the fragment.
TEST(fragmentParsingIgnoresTheHtmlEndTag) {
    CHECK_EQUAL(fragment(u"</body></html><!--x-->", {.localName = u"html"}), R"(| <head>
| <body>
| <!-- x -->
)");
}

// In a frameset context, </frameset> never pops the root, and closing an inner frameset stays in frameset.
TEST(fragmentParsingKeepsTheFramesetMode) {
    CHECK_EQUAL(fragment(u"</frameset><frame>", {.localName = u"frameset"}), "| <frame>\n");
    CHECK_EQUAL(fragment(u"<frameset></frameset><frame>", {.localName = u"frameset"}), R"(| <frameset>
| <frame>
)");
}

// The adoption agency's common ancestor may be the root: its nodes go to the fragment too.
TEST(fragmentParsingRunsTheAdoptionAgencyAtTheRoot) {
    CHECK_EQUAL(fragment(u"<a><p>x</a>y", {.localName = u"div"}), R"(| <a>
| <p>
|   <a>
|     "x"
|   "y"
)");
}

// Foster parenting with no table on the stack goes to the root (a fragment case), and so to the fragment.
TEST(fragmentParsingFosterParentsIntoTheFragment) {
    CHECK_EQUAL(fragment(u"<tr>a", {.localName = u"tbody"}), R"(| <tr>
| "a"
)");
}
