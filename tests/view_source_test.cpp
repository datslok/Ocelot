#include "test.h"

#include "dom/document.h"
#include "dom/tree_printer.h"
#include "html/view_source.h"

#include <string>

// View source's document (docs/research/VIEW_SOURCE.md): the source as one text in a pre, built, never parsed, and a
// meta saying it supports both colour schemes, so it follows the user's.

namespace {

std::string sourceTree(std::u16string source) {
    dom::Document document;
    html::buildSourceDocument(std::move(source), document);
    return dom::printTree(document);
}

} // namespace

// Markup stays text, and the first line feed stays too: the parser drops one after <pre>, but nothing is parsed here.
TEST(viewSourceKeepsMarkupAsText) {
    CHECK_EQUAL(sourceTree(u"\n<p>a &amp; b</p>\n"), R"(| <html>
|   <head>
|     <meta>
|       content="light dark"
|       name="color-scheme"
|   <body>
|     <pre>
|       "
<p>a &amp; b</p>
"
)");
}

// An empty file shows an empty pre, with no empty text in it.
TEST(viewSourceOfAnEmptyFileIsAnEmptyPre) {
    CHECK_EQUAL(sourceTree(u""), R"(| <html>
|   <head>
|     <meta>
|       content="light dark"
|       name="color-scheme"
|   <body>
|     <pre>
)");
}

// The document is a view-source one, so its own sheet styles it; a document starts as none.
TEST(viewSourceMarksItsDocument) {
    dom::Document document;
    CHECK(!document.isViewSource());
    html::buildSourceDocument(u"a", document);
    CHECK(document.isViewSource());
}
