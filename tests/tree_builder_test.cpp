#include "test.h"

#include "dom/document.h"
#include "dom/tree_printer.h"
#include "html/tree_builder.h"

#include <string>
#include <string_view>

// The tree builder's modes on small documents, one rule each, so a broken rule shows by name; WPT's tests
// (tests/wpt_tree_test.cpp) cover the combinations. Expected trees are raw strings in the tests' format.

namespace {

std::string tree(std::u16string_view text, bool scripting = false) {
    dom::Document document;
    html::parseDocument(text, document, scripting);
    return dom::printTree(document);
}

} // namespace

TEST(treeBuilderImpliesHtmlHeadAndBody) {
    CHECK_EQUAL(tree(u"Hi"), R"(| <html>
|   <head>
|   <body>
|     "Hi"
)");
}

// Initial and before html: the DOCTYPE and comments go to the document, leading whitespace is dropped.
TEST(treeBuilderPutsTheDoctypeAndEarlyCommentsOnTheDocument) {
    CHECK_EQUAL(tree(u" \n<!DOCTYPE html> <!--a--><html>"), R"(| <!DOCTYPE html>
| <!-- a -->
| <html>
|   <head>
|   <body>
)");
}

// In head keeps whitespace; its title is RCDATA, style RAWTEXT and script script data; link and meta are void.
TEST(treeBuilderParsesTheHeadsElements) {
    CHECK_EQUAL(tree(u"<head> <title>a&amp;<b></title><style>&amp;<i></style><script><x></script><meta><link>"),
                R"(| <html>
|   <head>
|     " "
|     <title>
|       "a&<b>"
|     <style>
|       "&amp;<i>"
|     <script>
|       "<x>"
|     <meta>
|     <link>
|   <body>
)");
}

// Text in the head ends it: the text goes into an implied body.
TEST(treeBuilderLeavesTheHeadAtText) {
    CHECK_EQUAL(tree(u"<head> x"), R"(| <html>
|   <head>
|     " "
|   <body>
|     "x"
)");
}

// With scripting off, noscript in the head holds markup (in head noscript); text there ends it.
TEST(treeBuilderParsesNoscriptInTheHeadWithoutScripting) {
    CHECK_EQUAL(tree(u"<head><noscript><link>x"), R"(| <html>
|   <head>
|     <noscript>
|       <link>
|   <body>
|     "x"
)");
}

// With scripting on, noscript holds raw text, in the head and in the body.
TEST(treeBuilderParsesNoscriptAsTextWithScripting) {
    CHECK_EQUAL(tree(u"<head><noscript><link></noscript><body><noscript><p></noscript>", true), R"(| <html>
|   <head>
|     <noscript>
|       "<link>"
|   <body>
|     <noscript>
|       "<p>"
)");
}

// After head: whitespace stays between head and body, and a head element after </head> goes back into the head.
TEST(treeBuilderPutsLateHeadElementsInTheHead) {
    CHECK_EQUAL(tree(u"<head></head> <meta><p>"), R"(| <html>
|   <head>
|     <meta>
|   " "
|   <body>
|     <p>
)");
}

// The html and body start tags in body add the attributes their elements lack.
TEST(treeBuilderMergesLateHtmlAndBodyAttributes) {
    CHECK_EQUAL(tree(u"<body a=1><html b=2 a=3><body a=4 c=5>"), R"(| <html>
|   a="3"
|   b="2"
|   <head>
|   <body>
|     a="1"
|     c="5"
)");
}

TEST(treeBuilderClosesAParagraphAtABlock) {
    CHECK_EQUAL(tree(u"<p>a<div>b</div><p>c<p>d"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       "a"
|     <div>
|       "b"
|     <p>
|       "c"
|     <p>
|       "d"
)");
}

// A heading closes an open p and a heading that is the current node; any heading end tag closes the open one.
TEST(treeBuilderClosesHeadings) {
    CHECK_EQUAL(tree(u"<p><h1>a<h2>b</h1>c"), R"(| <html>
|   <head>
|   <body>
|     <p>
|     <h1>
|       "a"
|     <h2>
|       "b"
|     "c"
)");
}

// li closes the open li, through elements that are not special, but not past a special one (other than div).
TEST(treeBuilderClosesListItems) {
    CHECK_EQUAL(tree(u"<ul><li>a<span><li>b<div><li>c<button><li>d"), R"(| <html>
|   <head>
|   <body>
|     <ul>
|       <li>
|         "a"
|         <span>
|       <li>
|         "b"
|         <div>
|       <li>
|         "c"
|         <button>
|           <li>
|             "d"
)");
}

// dd and dt close each other.
TEST(treeBuilderClosesDefinitionItems) {
    CHECK_EQUAL(tree(u"<dl><dt>a<dd>b<dt>c</dl>"), R"(| <html>
|   <head>
|   <body>
|     <dl>
|       <dt>
|         "a"
|       <dd>
|         "b"
|       <dt>
|         "c"
)");
}

// A newline right after <pre>, <listing> or <textarea> is dropped, only the first.
TEST(treeBuilderDropsTheNewlineAfterPreAndTextarea) {
    CHECK_EQUAL(tree(u"<pre>\n\na</pre><textarea>\nb</textarea>"), R"(| <html>
|   <head>
|   <body>
|     <pre>
|       "
a"
|     <textarea>
|       "b"
)");
}

// After <plaintext> everything is text, its end tag too.
TEST(treeBuilderReadsPlaintextToTheEnd) {
    CHECK_EQUAL(tree(u"<plaintext><b></plaintext>"), R"(| <html>
|   <head>
|   <body>
|     <plaintext>
|       "<b></plaintext>"
)");
}

// A button start tag closes an open button.
TEST(treeBuilderClosesAnOpenButton) {
    CHECK_EQUAL(tree(u"<button>a<button>b"), R"(| <html>
|   <head>
|   <body>
|     <button>
|       "a"
|     <button>
|       "b"
)");
}

// The form element pointer: a form inside a form is dropped, and </form> closes the form it points to.
TEST(treeBuilderIgnoresANestedForm) {
    CHECK_EQUAL(tree(u"<form><div><form>a</form>b"), R"(| <html>
|   <head>
|   <body>
|     <form>
|       <div>
|         "ab"
)");
}

// In body, </p> with no p open makes an empty one, and </br> is a br. (Before html, </p> is ignored.)
TEST(treeBuilderTurnsStrayEndTagsIntoElements) {
    CHECK_EQUAL(tree(u"</p><body></p></br>"), R"(| <html>
|   <head>
|   <body>
|     <p>
|     <br>
)");
}

// Void elements are popped at once; image becomes img.
TEST(treeBuilderPopsVoidElements) {
    CHECK_EQUAL(tree(u"<img>a<image>b<input>c<hr>d<source>e"), R"(| <html>
|   <head>
|   <body>
|     <img>
|     "a"
|     <img>
|     "b"
|     <input>
|     "c"
|     <hr>
|     "d"
|     <source>
|     "e"
)");
}

// Any other end tag closes the nearest element of its name, but stops at a special element.
TEST(treeBuilderStopsAnEndTagAtASpecialElement) {
    CHECK_EQUAL(tree(u"<span><div><x></span>a</x>b"), R"(| <html>
|   <head>
|   <body>
|     <span>
|       <div>
|         <x>
|           "a"
|         "b"
)");
}

// Text around an ignored token is one Text node: pending text continues the Text before it.
TEST(treeBuilderJoinsTextAcrossIgnoredTokens) {
    CHECK_EQUAL(tree(u"a</x>b<!DOCTYPE html>c"), R"(| <html>
|   <head>
|   <body>
|     "abc"
)");
}

// NULs in body are dropped.
TEST(treeBuilderDropsNullsInBody) {
    CHECK_EQUAL(tree(std::u16string_view(u"a\0b", 3)), R"(| <html>
|   <head>
|   <body>
|     "ab"
)");
}

// After </body>, a comment goes into html and after </html> into the document; text goes back into body.
TEST(treeBuilderPlacesWhatComesAfterTheBody) {
    CHECK_EQUAL(tree(u"<body></body><!--a--></html><!--b--> x"), R"(| <html>
|   <head>
|   <body>
|     " x"
|   <!-- a -->
| <!-- b -->
)");
}

// An end of file inside RCDATA closes the element.
TEST(treeBuilderClosesTextElementsAtTheEnd) {
    CHECK_EQUAL(tree(u"<title>a"), R"(| <html>
|   <head>
|     <title>
|       "a"
|   <body>
)");
}

// In a select, an option closes the open option; a nested select closes the outer one.
TEST(treeBuilderClosesOptionsAndSelects) {
    CHECK_EQUAL(tree(u"<select><option>a<option>b<select>c"), R"(| <html>
|   <head>
|   <body>
|     <select>
|       <option>
|         "a"
|       <option>
|         "b"
|     "c"
)");
}

// rt closes rb, but keeps rtc open.
TEST(treeBuilderClosesRubyParts) {
    CHECK_EQUAL(tree(u"<ruby><rb>a<rt>b<rtc>c<rt>d"), R"(| <html>
|   <head>
|   <body>
|     <ruby>
|       <rb>
|         "a"
|       <rt>
|         "b"
|       <rtc>
|         "c"
|         <rt>
|           "d"
)");
}

// The tokenizer's input may arrive in pieces: the tree is the same.
TEST(treeBuilderTakesInputInPieces) {
    dom::Document document;
    html::TreeBuilder builder(document, false);
    builder.appendInput(u"<p>a");
    CHECK(!builder.run());
    builder.appendInput(u"b</p>");
    builder.closeInput();
    CHECK(builder.run());
    CHECK_EQUAL(dom::printTree(document), R"(| <html>
|   <head>
|   <body>
|     <p>
|       "ab"
)");
}
