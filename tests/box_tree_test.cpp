#include "test.h"

#include "css/style_resolver.h"
#include "dom/document.h"
#include "html/tree_builder.h"
#include "layout/box_tree.h"
#include "layout/box_tree_printer.h"

#include <string>
#include <string_view>

// The box tree from a page's DOM and its default styles (https://www.w3.org/TR/CSS2/visuren.html#box-gen,
// https://drafts.csswg.org/css-display-3/#box-generation; docs/research/FIRST_LAYOUT.md), printed as --dump layout
// prints it. Expected trees are raw strings, a line a box.

namespace {

// The page's boxes, printed; the markup parsed as a document with scripting off.
std::string boxesOf(std::u16string_view markup) {
    dom::Document document;
    html::parseDocument(markup, document, false);
    css::StyleSettings settings;
    css::StyleResolver resolver(settings);
    const layout::BoxTree tree(document, resolver);
    return layout::printBoxTree(tree);
}

// The boxes of a document built by hand.
std::string boxesOf(const dom::Document& document) {
    css::StyleSettings settings;
    css::StyleResolver resolver(settings);
    return layout::printBoxTree(layout::BoxTree(document, resolver));
}

} // namespace

// head and what is in it are display: none; the white space between blocks, tabs too, makes no box
// (CSS 2.1 §9.2.2.1).
TEST(boxTreeMakesBlocksAndHidesTheHead) {
    CHECK_EQUAL(boxesOf(u"<!DOCTYPE html><html><head><title>T</title></head>\n<body>\n\t<p>Hello</p>\n</body></html>"),
                std::string(R"(Viewport
  Block <html>
    Block <body>
      Block <p>
        Text "Hello"
)"));
}

// Inline boxes and text inside a paragraph, white space included: lines collapse it later.
TEST(boxTreeKeepsInlineContentWhole) {
    CHECK_EQUAL(boxesOf(u"<p>Hello <b>bold</b> world</p>"), std::string(R"(Viewport
  Block <html>
    Block <body>
      Block <p>
        Text "Hello "
        Inline <b>
          Text "bold"
        Text " world"
)"));
}

// CSS 2.1 §9.2.1.1: inline content beside blocks is wrapped in anonymous blocks, a run of collapsible white space
// alone dropped.
TEST(boxTreeWrapsInlinesBesideBlocksInAnonymousBlocks) {
    CHECK_EQUAL(boxesOf(u"<div>before <i>x</i><div>inside</div> <p>para</p> after</div>"), std::string(R"(Viewport
  Block <html>
    Block <body>
      Block <div>
        Block (anonymous)
          Text "before "
          Inline <i>
            Text "x"
        Block <div>
          Text "inside"
        Block <p>
          Text "para"
        Block (anonymous)
          Text " after"
)"));
}

// White space that does not collapse (pre's) is content: it keeps its anonymous block.
TEST(boxTreeKeepsWhiteSpaceThatDoesNotCollapse) {
    CHECK_EQUAL(boxesOf(u"<pre><div>a</div>  <div>b</div></pre>"), std::string(R"(Viewport
  Block <html>
    Block <body>
      Block <pre>
        Block <div>
          Text "a"
        Block (anonymous)
          Text "  "
        Block <div>
          Text "b"
)"));
}

// A block inside an inline stays one item of the inline's content, as Chromium, Servo and Ladybird, rather than
// CSS 2.1 §9.2.1.1's splitting of the inline around it: the same picture, one box an element.
TEST(boxTreeKeepsABlockInsideAnInline) {
    CHECK_EQUAL(boxesOf(u"<div><span>a<div>b</div>c</span></div>"), std::string(R"(Viewport
  Block <html>
    Block <body>
      Block <div>
        Inline <span>
          Text "a"
          Block <div>
            Text "b"
          Text "c"
)"));
}

// display: none takes its whole subtree; comments make no box; br is a forced break (HTML §15.3.4).
TEST(boxTreeLeavesOutHiddenElementsAndComments) {
    CHECK_EQUAL(boxesOf(u"<p>a<script>x()</script><!-- c --><br>b<style>p{}</style></p>"), std::string(R"(Viewport
  Block <html>
    Block <body>
      Block <p>
        Text "a"
        LineBreak <br>
        Text "b"
)"));
}

// Lists and tables are blocks until markers and table layout; SVG elements are named as the DOM printer names them.
TEST(boxTreeLaysListsAndTablesOutAsBlocks) {
    CHECK_EQUAL(boxesOf(u"<ul><li>one</li></ul><table><tr><td>cell</td></tr></table><svg></svg>"),
                std::string(R"(Viewport
  Block <html>
    Block <body>
      Block <ul>
        Block <li>
          Text "one"
      Block <table>
        Block <tbody>
          Block <tr>
            Block <td>
              Text "cell"
      Block (anonymous)
        Inline <svg svg>
)"));
}

// The dump shows text's line breaks, tabs, quotes, backslashes and other control characters escaped, so each box
// stays one line.
TEST(boxTreePrinterEscapesText) {
    CHECK_EQUAL(boxesOf(u"<pre>a\n\tb \"c\" \\ \x01</pre>"), std::string(R"(Viewport
  Block <html>
    Block <body>
      Block <pre>
        Text "a\n\tb \"c\" \\ \x01"
)"));
}

// https://drafts.csswg.org/css-display-3/#root: the root element's box is always a block. An empty text node makes no
// box.
TEST(boxTreeBlockifiesTheRoot) {
    dom::Document document;
    dom::Element& root = document.createElement(dom::Namespace::html, dom::LocalName::span);
    dom::append(root, document);
    dom::append(document.createText(u"x"), root);
    dom::append(document.createText(u""), root);
    CHECK_EQUAL(boxesOf(document), std::string(R"(Viewport
  Block <span>
    Text "x"
)"));
    css::StyleSettings settings;
    css::StyleResolver resolver(settings);
    const layout::BoxTree tree(document, resolver);
    CHECK(tree.viewport().firstChild->style->box->display == css::Display::inline_);
}

// No root element, or a hidden one: the viewport alone.
TEST(boxTreeOfAnEmptyDocumentIsTheViewport) {
    dom::Document empty;
    CHECK_EQUAL(boxesOf(empty), std::string("Viewport\n"));
    dom::Document hidden;
    dom::Element& head = hidden.createElement(dom::Namespace::html, dom::LocalName::head);
    dom::append(head, hidden);
    dom::append(hidden.createText(u"x"), head);
    CHECK_EQUAL(boxesOf(hidden), std::string("Viewport\n"));
}

// An anonymous block inherits from the box around it, its other properties initial (CSS 2.1 §9.2.1.1); text has its
// parent element's style; one anonymous style serves every anonymous block of one parent.
TEST(boxTreeGivesAnonymousBlocksAndTextTheirStyles) {
    dom::Document document;
    html::parseDocument(u"<pre>a<div>b</div>c</pre>", document, false);
    css::StyleSettings settings;
    css::StyleResolver resolver(settings);
    const layout::BoxTree tree(document, resolver);
    const layout::Box& pre = *tree.viewport().firstChild->firstChild->firstChild;
    const layout::Box& first = *pre.firstChild;
    const layout::Box& last = *pre.lastChild;
    REQUIRE(first.node == nullptr);
    REQUIRE(last.node == nullptr);
    CHECK(first.style == last.style);
    CHECK(first.style->inherited == pre.style->inherited);
    CHECK(first.style->box->display == css::Display::block);
    CHECK(first.style->box->margin == css::BoxSides{});
    CHECK(first.firstChild->style == pre.style);
    CHECK(!pre.childrenInline);
    CHECK(first.childrenInline);
}
