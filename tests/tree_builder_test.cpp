#include "test.h"

#include "dom/document.h"
#include "dom/option_element.h"
#include "dom/tree_printer.h"
#include "html/tree_builder.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The tree builder's modes on small documents, one rule each, so a broken rule shows by name; WPT's tests
// (tests/wpt_tree_test.cpp) cover the combinations. Expected trees are raw strings in the tests' format.

namespace {

std::string tree(std::u16string_view text, bool scripting = false) {
    dom::Document document;
    html::parseDocument(text, document, scripting);
    return dom::printTree(document);
}

std::u16string repeat(std::u16string_view text, int count) {
    std::u16string result;
    for (int index = 0; index < count; ++index) {
        result += text;
    }
    return result;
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

// Formatting elements closed early are reopened before text, as copies with their token's attributes, once.
TEST(treeBuilderReopensFormattingElements) {
    CHECK_EQUAL(tree(u"<p><b id=x><i>1</p>2<br>3"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       <b>
|         id="x"
|         <i>
|           "1"
|     <b>
|       id="x"
|       <i>
|         "2"
|         <br>
|         "3"
)");
}

// A formatting element its end tag closed is not reopened.
TEST(treeBuilderLeavesClosedFormattingElementsClosed) {
    CHECK_EQUAL(tree(u"<p><b>1</b></p>2"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       <b>
|         "1"
|     "2"
)");
}

// An end tag for a formatting element no longer open drops it from the list, so it is not reopened.
TEST(treeBuilderForgetsFormattingElementsClosedByOthers) {
    CHECK_EQUAL(tree(u"<div><b>1</div></b>2"), R"(| <html>
|   <head>
|   <body>
|     <div>
|       <b>
|         "1"
|     "2"
)");
}

// Only the last three of a tag with the same attributes are reopened: Noah's Ark.
TEST(treeBuilderReopensAtMostThreeOfAFamily) {
    CHECK_EQUAL(tree(u"<p><b><b><b><b>1</p>2"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       <b>
|         <b>
|           <b>
|             <b>
|               "1"
|     <b>
|       <b>
|         <b>
|           "2"
)");
}

// The marker an object leaves hides the formatting before it: an a inside does not close the a outside.
TEST(treeBuilderHidesFormattingBehindAMarker) {
    CHECK_EQUAL(tree(u"<a>1<object><a>2</object>3"), R"(| <html>
|   <head>
|   <body>
|     <a>
|       "1"
|       <object>
|         <a>
|           "2"
|       "3"
)");
}

// The object's end tag clears the formatting inside it, so none of it is reopened after.
TEST(treeBuilderClearsFormattingAtTheObjectsEnd) {
    CHECK_EQUAL(tree(u"<object><b>1</object>2"), R"(| <html>
|   <head>
|   <body>
|     <object>
|       <b>
|         "1"
|     "2"
)");
}

// A link inside a link closes the first; so does a nobr inside a nobr.
TEST(treeBuilderClosesAnAOrNobrBeforeAnother) {
    CHECK_EQUAL(tree(u"<a href=x>1<a href=y>2"), R"(| <html>
|   <head>
|   <body>
|     <a>
|       href="x"
|       "1"
|     <a>
|       href="y"
|       "2"
)");
    CHECK_EQUAL(tree(u"<nobr>1<nobr>2"), R"(| <html>
|   <head>
|   <body>
|     <nobr>
|       "1"
|     <nobr>
|       "2"
)");
}

// A formatting element closed outside the block inside it: the block moves into a copy of the formatting element's
// parent's chain, and the block's contents go into a copy of the formatting element. The agency's rounds repeat
// until no block is below; then the copy is closed.
TEST(treeBuilderAdoptsTheFurthestBlock) {
    CHECK_EQUAL(tree(u"<a href=x>1<p>2</a>3"), R"(| <html>
|   <head>
|   <body>
|     <a>
|       href="x"
|       "1"
|     <p>
|       <a>
|         href="x"
|         "2"
|       "3"
)");
}

// The formatting elements between are copied around the block; other elements between are closed and left behind.
TEST(treeBuilderCopiesTheFormattingElementsBetween) {
    CHECK_EQUAL(tree(u"<b><i id=y>1<p>2</b>3"), R"(| <html>
|   <head>
|   <body>
|     <b>
|       <i>
|         id="y"
|         "1"
|     <i>
|       id="y"
|       <p>
|         <b>
|           "2"
|         "3"
)");
    CHECK_EQUAL(tree(u"<b><span>1<p>2</b>3</p>4"), R"(| <html>
|   <head>
|   <body>
|     <b>
|       <span>
|         "1"
|     <p>
|       <b>
|         "2"
|       "3"
|     "4"
)");
}

// Past the inner loop's third element, formatting elements are dropped instead of copied: here the i.
TEST(treeBuilderCopiesAtMostThreeFormattingElementsBetween) {
    CHECK_EQUAL(tree(u"<b><i><u><s><em>1<p>2</b>3"), R"(| <html>
|   <head>
|   <body>
|     <b>
|       <i>
|         <u>
|           <s>
|             <em>
|               "1"
|     <u>
|       <s>
|         <em>
|           <p>
|             <b>
|               "2"
|             "3"
)");
}

// The agency stops after 8 rounds: of ten blocks, the last two are left inside the eighth copy.
TEST(treeBuilderAdoptsForAtMostEightRounds) {
    CHECK_EQUAL(tree(u"<b><div><div><div><div><div><div><div><div><div><div>x</b>y"), R"(| <html>
|   <head>
|   <body>
|     <b>
|     <div>
|       <b>
|       <div>
|         <b>
|         <div>
|           <b>
|           <div>
|             <b>
|             <div>
|               <b>
|               <div>
|                 <b>
|                 <div>
|                   <b>
|                   <div>
|                     <b>
|                       <div>
|                         <div>
|                           "xy"
)");
}

// The copy of the formatting element goes into the list after the first element copied: here after the i, so the
// b reopens inside it.
TEST(treeBuilderPutsTheCopyAtTheBookmark) {
    CHECK_EQUAL(tree(u"<b><i>" + repeat(u"<div>", 9) + u"</b>" + repeat(u"</div>", 9) + u"x"),
                R"(| <html>
|   <head>
|   <body>
|     <b>
|       <i>
|     <i>
|       <div>
|         <b>
|         <div>
|           <b>
|           <div>
|             <b>
|             <div>
|               <b>
|               <div>
|                 <b>
|                 <div>
|                   <b>
|                   <div>
|                     <b>
|                     <div>
|                       <b>
|                         <div>
|       <b>
|         "x"
)");
}

// In no-quirks mode a table closes an open p; in quirks mode it nests inside.
TEST(treeBuilderClosesAPBeforeATableUnlessQuirks) {
    CHECK_EQUAL(tree(u"<!DOCTYPE html><p><table>"),
                R"(| <!DOCTYPE html>
| <html>
|   <head>
|   <body>
|     <p>
|     <table>
)");
    CHECK_EQUAL(tree(u"<p><table>"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       <table>
)");
}

// Text in a table goes before it, the whole run when any of it is not whitespace, NULs dropped; whitespace alone stays.
TEST(treeBuilderFosterParentsTextInATable) {
    CHECK_EQUAL(tree(u"<table>x</table>"), R"(| <html>
|   <head>
|   <body>
|     "x"
|     <table>
)");
    CHECK_EQUAL(tree(u"<table> x </table>"), R"(| <html>
|   <head>
|   <body>
|     " x "
|     <table>
)");
    CHECK_EQUAL(tree(u"<table> </table>"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       " "
)");
    // Foster parenting ends with the token: after an element or text sent before the table, whitespace and comments
    // stay in it.
    CHECK_EQUAL(tree(u"<table><div></div> </table>"), R"(| <html>
|   <head>
|   <body>
|     <div>
|     <table>
|       " "
)");
    CHECK_EQUAL(tree(u"<table>x<!--c--> </table>"), R"(| <html>
|   <head>
|   <body>
|     "x"
|     <table>
|       <!-- c -->
|       " "
)");
    // Without its NUL the run is whitespace, so it stays.
    CHECK_EQUAL(tree(std::u16string_view(u"<table>\0 ", 9)),
                R"(| <html>
|   <head>
|   <body>
|     <table>
|       " "
)");
}

// Elements in a table go before it too, and a formatting element closed by the table's end reopens after it.
TEST(treeBuilderFosterParentsElementsInATable) {
    CHECK_EQUAL(tree(u"<table><div>1</div></table>"),
                R"(| <html>
|   <head>
|   <body>
|     <div>
|       "1"
|     <table>
)");
    CHECK_EQUAL(tree(u"<table><b>1</table>2"),
                R"(| <html>
|   <head>
|   <body>
|     <b>
|       "1"
|     <table>
|     <b>
|       "2"
)");
}

// A table inside a table closes the first; after a table's end tag, text is the body's again.
TEST(treeBuilderEndsATableAtAnotherTableOrItsEndTag) {
    CHECK_EQUAL(tree(u"<table><table>x"),
                R"(| <html>
|   <head>
|   <body>
|     <table>
|     "x"
|     <table>
)");
    CHECK_EQUAL(tree(u"<table></table>x"), R"(| <html>
|   <head>
|   <body>
|     <table>
|     "x"
)");
    // Back in body, a second table opens; in table would ignore it.
    CHECK_EQUAL(tree(u"<table></table><table>"), R"(| <html>
|   <head>
|   <body>
|     <table>
|     <table>
)");
}

// A hidden input and a form stay in the table, empty; other inputs and the form's text go before it.
TEST(treeBuilderKeepsHiddenInputsAndFormsInATable) {
    CHECK_EQUAL(tree(u"<table><input type=HIDDEN><input>"),
                R"(| <html>
|   <head>
|   <body>
|     <input>
|     <table>
|       <input>
|         type="HIDDEN"
)");
    CHECK_EQUAL(tree(u"<table><form>x"),
                R"(| <html>
|   <head>
|   <body>
|     "x"
|     <table>
|       <form>
)");
}

// Style, script, comments and processing instructions stay in the table.
TEST(treeBuilderKeepsScriptsAndCommentsInATable) {
    CHECK_EQUAL(tree(u"<table><style>a</style><script>b</script>"),
                R"(| <html>
|   <head>
|   <body>
|     <table>
|       <style>
|         "a"
|       <script>
|         "b"
)");
    CHECK_EQUAL(tree(u"<table><!--c--><?p d?>"),
                R"(| <html>
|   <head>
|   <body>
|     <table>
|       <!-- c -->
|       <?p d?>
)");
}

// A row or cell straight in a table gets a tbody, and a cell a row; an explicit section keeps its attributes.
TEST(treeBuilderImpliesTheSectionAndRowOfACell) {
    CHECK_EQUAL(tree(u"<table><tr><td>1"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
)");
    CHECK_EQUAL(tree(u"<table><td>1"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
)");
    CHECK_EQUAL(tree(u"<table><thead id=x><tr><th>1"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <thead>
|         id="x"
|         <tr>
|           <th>
|             "1"
)");
}

// A new section, row or cell closes the open one of its kind.
TEST(treeBuilderClosesCellsRowsAndSectionsAtTheirNext) {
    CHECK_EQUAL(tree(u"<table><thead><tr><td>1<tbody><tr><td>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <thead>
|         <tr>
|           <td>
|             "1"
|       <tbody>
|         <tr>
|           <td>
|             "2"
)");
    CHECK_EQUAL(tree(u"<table><tr><td>1<tr><td>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
|         <tr>
|           <td>
|             "2"
)");
    CHECK_EQUAL(tree(u"<table><td>1<td>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
|           <td>
|             "2"
)");
}

// After a cell, row or section end tag, text is the table's again and goes before it; a table's end tag in a cell
// closes it all. Other end tags in a cell are in body's.
TEST(treeBuilderEndsCellsRowsAndTables) {
    CHECK_EQUAL(tree(u"<table><td>1</td>2"), R"(| <html>
|   <head>
|   <body>
|     "2"
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
)");
    CHECK_EQUAL(tree(u"<table><tr><td>1</tr>2"), R"(| <html>
|   <head>
|   <body>
|     "2"
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
)");
    CHECK_EQUAL(tree(u"<table><td>1</tbody>2"), R"(| <html>
|   <head>
|   <body>
|     "2"
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
)");
    CHECK_EQUAL(tree(u"<table><td>1</table>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
|     "2"
)");
    CHECK_EQUAL(tree(u"<table><td>1</p>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
|             <p>
|             "2"
)");
}

// A cell's marker keeps formatting from outside it from reopening inside, and its end clears the formatting inside.
TEST(treeBuilderKeepsFormattingOutOfCells) {
    CHECK_EQUAL(tree(u"<b><table><td>1"), R"(| <html>
|   <head>
|   <body>
|     <b>
|       <table>
|         <tbody>
|           <tr>
|             <td>
|               "1"
)");
    CHECK_EQUAL(tree(u"<table><td><b>1</td><td>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             <b>
|               "1"
|           <td>
|             "2"
)");
}

// Closing a table in a cell is back in the cell; closing a template in a row or section is back in it.
TEST(treeBuilderResetsToTheCellRowOrSection) {
    CHECK_EQUAL(tree(u"<table><td><table></table>1"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             <table>
|             "1"
)");
    CHECK_EQUAL(tree(u"<table><tr><template></template><td>"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <template>
|             content
|           <td>
)");
    CHECK_EQUAL(tree(u"<table><tbody><template></template><tr>"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <template>
|           content
|         <tr>
)");
}

// After a section's or row's end tag, the next row or cell opens a new one.
TEST(treeBuilderOpensANewSectionOrRowAfterItsEndTag) {
    CHECK_EQUAL(tree(u"<table><tbody><tr><td>1</tbody><tr><td>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
|       <tbody>
|         <tr>
|           <td>
|             "2"
)");
    CHECK_EQUAL(tree(u"<table><tr><td>1</tr><td>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
|         <tr>
|           <td>
|             "2"
)");
}

// Formatting closed before a table does not reopen in its cells, and formatting left open in a cell does not reopen
// in the text sent before the table once the cell ends.
TEST(treeBuilderKeepsCellFormattingInTheCell) {
    CHECK_EQUAL(tree(u"<p><b>1</p><table><td>2"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       <b>
|         "1"
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "2"
)");
    CHECK_EQUAL(tree(u"<table><td><b>1</td>2"), R"(| <html>
|   <head>
|   <body>
|     "2"
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             <b>
|               "1"
)");
    CHECK_EQUAL(tree(u"<table><td><b>1<tr>2"), R"(| <html>
|   <head>
|   <body>
|     "2"
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             <b>
|               "1"
|         <tr>
)");
}

// After a table inside a cell, the cell's in body rules hold: a form stays open, which in a row it would not.
TEST(treeBuilderStaysInACellAfterANestedTable) {
    CHECK_EQUAL(tree(u"<table><td><table></table><form>1"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             <table>
|             <form>
|               "1"
)");
}

// A row closes what was open above the table: here a b sent before it.
TEST(treeBuilderClearsTheStackBackToTheTable) {
    CHECK_EQUAL(tree(u"<table><b><tr><td>1"), R"(| <html>
|   <head>
|   <body>
|     <b>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
)");
}

// A template's end tag resets the mode: here from the cell inside it to the table section, so the table ends.
TEST(treeBuilderResetsAtATemplatesEnd) {
    CHECK_EQUAL(tree(u"<table><thead><template><td></template></table>x"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <thead>
|         <template>
|           content
|             <td>
|     "x"
)");
}

// A caption ends at its end tag, at a table part or at the table's end; other end tags in it are ignored.
TEST(treeBuilderParsesACaption) {
    CHECK_EQUAL(tree(u"<table><caption>1</caption><tr><td>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <caption>
|         "1"
|       <tbody>
|         <tr>
|           <td>
|             "2"
)");
    CHECK_EQUAL(tree(u"<table><caption>1<tr><td>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <caption>
|         "1"
|       <tbody>
|         <tr>
|           <td>
|             "2"
)");
    CHECK_EQUAL(tree(u"<table><caption>1</table>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <caption>
|         "1"
|     "2"
)");
    CHECK_EQUAL(tree(u"<table><caption>1</td>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <caption>
|         "12"
)");
    CHECK_EQUAL(tree(u"<table><td>1<caption>2"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <tbody>
|         <tr>
|           <td>
|             "1"
|       <caption>
|         "2"
)");
}

// A caption's marker keeps formatting from before the table out, and its end clears the formatting inside.
TEST(treeBuilderKeepsCaptionFormattingInTheCaption) {
    CHECK_EQUAL(tree(u"<p><b>1</p><table><caption>2"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       <b>
|         "1"
|     <table>
|       <caption>
|         "2"
)");
    CHECK_EQUAL(tree(u"<table><caption><b>1</caption>2"), R"(| <html>
|   <head>
|   <body>
|     "2"
|     <table>
|       <caption>
|         <b>
|           "1"
)");
}

// Columns go in a column group, an implied one for a lone col; whitespace and comments stay in it, and anything else
// closes it for the table to take.
TEST(treeBuilderParsesAColumnGroup) {
    CHECK_EQUAL(tree(u"<table><colgroup><col span=2></colgroup><tr>"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <colgroup>
|         <col>
|           span="2"
|       <tbody>
|         <tr>
)");
    CHECK_EQUAL(tree(u"<table><col><tr>"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <colgroup>
|         <col>
|       <tbody>
|         <tr>
)");
    CHECK_EQUAL(tree(u"<table><colgroup> x"), R"(| <html>
|   <head>
|   <body>
|     "x"
|     <table>
|       <colgroup>
|         " "
)");
    CHECK_EQUAL(tree(u"<table><colgroup><tbody>"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <colgroup>
|       <tbody>
)");
    CHECK_EQUAL(tree(u"<table><colgroup><!--c--></col>"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <colgroup>
|         <!-- c -->
)");
}

// Closing a table in a caption is back in the caption; closing a template in a column group is back in it.
TEST(treeBuilderResetsToTheCaptionOrColumnGroup) {
    CHECK_EQUAL(tree(u"<table><caption><table></table>1"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <caption>
|         <table>
|         "1"
)");
    CHECK_EQUAL(tree(u"<table><colgroup><template></template><col>"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <colgroup>
|         <template>
|           content
|         <col>
)");
}

// A body end tag in a caption is ignored: the caption still ends at its own end tag.
TEST(treeBuilderIgnoresBodyEndTagsInACaption) {
    CHECK_EQUAL(tree(u"<table><caption>1</body></caption>2"), R"(| <html>
|   <head>
|   <body>
|     "2"
|     <table>
|       <caption>
|         "1"
)");
}

// After a column group's end tag, whitespace is the table's and a col opens a new group.
TEST(treeBuilderLeavesAColumnGroupAtItsEndTag) {
    CHECK_EQUAL(tree(u"<table><colgroup></colgroup> <col>"), R"(| <html>
|   <head>
|   <body>
|     <table>
|       <colgroup>
|       " "
|       <colgroup>
|         <col>
)");
}

// After a table inside a caption, the caption still ends at its end tag.
TEST(treeBuilderStaysInACaptionAfterANestedTable) {
    CHECK_EQUAL(tree(u"<table><caption><table></table>1</caption>2"), R"(| <html>
|   <head>
|   <body>
|     "2"
|     <table>
|       <caption>
|         <table>
|         "1"
)");
}

// A template's children go into its contents, in head or in body; its end tag returns to the mode around it.
TEST(treeBuilderPutsATemplatesChildrenInItsContents) {
    CHECK_EQUAL(tree(u"<template>1</template>"), R"(| <html>
|   <head>
|     <template>
|       content
|         "1"
|   <body>
)");
    CHECK_EQUAL(tree(u"<body><template><div>2</div></template>3"), R"(| <html>
|   <head>
|   <body>
|     <template>
|       content
|         <div>
|           "2"
|     "3"
)");
    CHECK_EQUAL(tree(u"<template><template>1</template>2</template>"), R"(| <html>
|   <head>
|     <template>
|       content
|         <template>
|           content
|             "1"
|         "2"
|   <body>
)");
}

// A template pushes a marker: formatting outside is not reopened inside, and formatting inside ends with it.
TEST(treeBuilderKeepsFormattingOutOfATemplate) {
    CHECK_EQUAL(tree(u"<p><b>1</p><template>2</template>3"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       <b>
|         "1"
|     <template>
|       content
|         "2"
|     <b>
|       "3"
)");
    CHECK_EQUAL(tree(u"<template><b>1</template>2"), R"(| <html>
|   <head>
|     <template>
|       content
|         <b>
|           "1"
|   <body>
|     "2"
)");
}

// The first start tag picks the mode: a table's parts, a column, a row, a cell, or a body for anything else.
TEST(treeBuilderParsesATemplatesContentsAsItsFirstTagSays) {
    CHECK_EQUAL(tree(u"<template><caption>1"), R"(| <html>
|   <head>
|     <template>
|       content
|         <caption>
|           "1"
|   <body>
)");
    CHECK_EQUAL(tree(u"<template><colgroup><col>"), R"(| <html>
|   <head>
|     <template>
|       content
|         <colgroup>
|           <col>
|   <body>
)");
    CHECK_EQUAL(tree(u"<template><tbody><tr>"), R"(| <html>
|   <head>
|     <template>
|       content
|         <tbody>
|           <tr>
|   <body>
)");
    CHECK_EQUAL(tree(u"<template><col>"), R"(| <html>
|   <head>
|     <template>
|       content
|         <col>
|   <body>
)");
    CHECK_EQUAL(tree(u"<template><tr><td>1"), R"(| <html>
|   <head>
|     <template>
|       content
|         <tr>
|           <td>
|             "1"
|   <body>
)");
    CHECK_EQUAL(tree(u"<template><td>1"), R"(| <html>
|   <head>
|     <template>
|       content
|         <td>
|           "1"
|   <body>
)");
    CHECK_EQUAL(tree(u"<template><div><tr>2"), R"(| <html>
|   <head>
|     <template>
|       content
|         <div>
|           "2"
|   <body>
)");
}

// Other end tags are ignored in a template, and a template's end tag without one open.
TEST(treeBuilderIgnoresStrayEndTagsInATemplate) {
    CHECK_EQUAL(tree(u"<template></p>1</template>"), R"(| <html>
|   <head>
|     <template>
|       content
|         "1"
|   <body>
)");
    CHECK_EQUAL(tree(u"</template>1"), R"(| <html>
|   <head>
|   <body>
|     "1"
)");
}

// The end of the file closes an open template and goes on in the mode around it: here in head, so a body follows.
TEST(treeBuilderClosesATemplateAtTheEnd) {
    CHECK_EQUAL(tree(u"<template><div>1"), R"(| <html>
|   <head>
|     <template>
|       content
|         <div>
|           "1"
|   <body>
)");
}

// Closing a table in a template is back in the template's mode, here in body.
TEST(treeBuilderResetsToTheTemplatesMode) {
    CHECK_EQUAL(tree(u"<template><table></table>1</template>"), R"(| <html>
|   <head>
|     <template>
|       content
|         <table>
|         "1"
|   <body>
)");
}

// Text misnested in a table goes before the table in the contents, or after the row when the template is nearer.
TEST(treeBuilderFosterParentsIntoTheContents) {
    CHECK_EQUAL(tree(u"<template><table>1"), R"(| <html>
|   <head>
|     <template>
|       content
|         "1"
|         <table>
|   <body>
)");
    CHECK_EQUAL(tree(u"<template><tr>2"), R"(| <html>
|   <head>
|     <template>
|       content
|         <tr>
|         "2"
|   <body>
)");
}

// The adoption agency moves the furthest block into the template's contents, not the template.
TEST(treeBuilderAdoptsIntoTheContents) {
    CHECK_EQUAL(tree(u"<template><a><p>1</a>2</template>"), R"(| <html>
|   <head>
|     <template>
|       content
|         <a>
|         <p>
|           <a>
|             "1"
|           "2"
|   <body>
)");
}

// Head's tags in a template are in head's rules and leave the choice of mode to the next tag: here a row's.
TEST(treeBuilderLetsHeadTagsInATemplatePickNoMode) {
    CHECK_EQUAL(tree(u"<template><meta><tr>"), R"(| <html>
|   <head>
|     <template>
|       content
|         <meta>
|         <tr>
|   <body>
)");
}

// After head, a frameset takes the body's place; framesets nest, a frame closes at once, its end tag closes one.
TEST(treeBuilderParsesAFrameset) {
    CHECK_EQUAL(tree(u"<frameset><frame></frameset>"), R"(| <html>
|   <head>
|   <frameset>
|     <frame>
)");
    CHECK_EQUAL(tree(u"<head></head><frameset>"), R"(| <html>
|   <head>
|   <frameset>
)");
    CHECK_EQUAL(tree(u"<frameset><frameset><frame></frameset><frame></frameset>"), R"(| <html>
|   <head>
|   <frameset>
|     <frameset>
|       <frame>
|     <frame>
)");
}

// In frameset, each whitespace character is kept and any other dropped; other tags are ignored, html's go to in body,
// noframes to in head.
TEST(treeBuilderKeepsOnlyWhitespaceAndCommentsInAFrameset) {
    CHECK_EQUAL(tree(u"<frameset>a b<!--c--><div></div></frameset>"), R"(| <html>
|   <head>
|   <frameset>
|     " "
|     <!-- c -->
)");
    CHECK_EQUAL(tree(u"<frameset><html a=b><noframes>x</noframes>"), R"(| <html>
|   a="b"
|   <head>
|   <frameset>
|     <noframes>
|       "x"
)");
    CHECK_EQUAL(tree(u"<frameset></div></frameset>"), R"(| <html>
|   <head>
|   <frameset>
)");
}

// After the frameset, whitespace, comments and noframes stay in the html element; after its end tag, comments go to
// the document.
TEST(treeBuilderParsesAfterTheFrameset) {
    CHECK_EQUAL(tree(u"<frameset></frameset>a b<!--c--><noframes>x</noframes><div></html>"), R"(| <html>
|   <head>
|   <frameset>
|   " "
|   <!-- c -->
|   <noframes>
|     "x"
)");
    CHECK_EQUAL(tree(u"<frameset></frameset></html> a<!--c--><noframes>x</noframes>"), R"(| <html>
|   <head>
|   <frameset>
|   " "
|   <noframes>
|     "x"
| <!-- c -->
)");
    CHECK_EQUAL(tree(u"<frameset></frameset></frameset><frame>"), R"(| <html>
|   <head>
|   <frameset>
)");
}

// In body, a frameset replaces the body and closes what is open in it, then goes on in frameset, unless the page
// already has content.
TEST(treeBuilderReplacesTheBodyWithAFrameset) {
    CHECK_EQUAL(tree(u"<div><frameset><frame>"), R"(| <html>
|   <head>
|   <frameset>
|     <frame>
)");
    CHECK_EQUAL(tree(u"<body><div><b>1</b><frameset>"), R"(| <html>
|   <head>
|   <body>
|     <div>
|       <b>
|         "1"
)");
    CHECK_EQUAL(tree(u"<p>x<frameset>"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       "x"
)");
}

// A template in body makes the page a body's; one in head does not, as the implied body sets frameset-ok again.
TEST(treeBuilderLetsATemplateStopAFrameset) {
    CHECK_EQUAL(tree(u"<p><template></template><frameset>"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       <template>
|         content
)");
    CHECK_EQUAL(tree(u"<template></template><frameset>"), R"(| <html>
|   <head>
|     <template>
|       content
|   <frameset>
)");
}

// The parser's inserts run the option steps: the last option with a selected attribute is the one selected, and in a
// select without one, the first.
TEST(treeBuilderLeavesOneOptionSelected) {
    dom::Document document;
    html::parseDocument(u"<select><option>a<option selected>b<option>c</select>" u"<select><option>d<option>e</select>",
                        document, false);
    std::string pattern;
    for (dom::Node* node = &document; node != nullptr; node = dom::nextInTreeOrder(*node, document)) {
        const dom::Element* element = node->as<dom::Element>();
        if (element != nullptr && element->is(dom::Namespace::html, dom::LocalName::option)) {
            pattern += dom::selectedness(*element) ? 'x' : '-';
        }
    }
    CHECK_EQUAL(pattern, "-x-x-");
}

// Parsing ends with a microtask checkpoint, so the selectedcontent updates queued meanwhile have run: none is left.
TEST(treeBuilderRunsTheMicrotasksWhenParsingEnds) {
    dom::Document document;
    html::parseDocument(u"<select><button><selectedcontent></button><option>x", document, false);
    CHECK(document.microtaskQueue().size() == 0);
}

// An option nested in the selected one is copied once: a copied option joins no select (ours, as the spec's would
// copy again without end).
TEST(treeBuilderCopiesANestedOptionOnce) {
    CHECK_EQUAL(tree(u"<select><button><selectedcontent></button><option><div><option selected>x"), R"(| <html>
|   <head>
|   <body>
|     <select>
|       <button>
|         <selectedcontent>
|           <div>
|             <option>
|               selected=""
|               "x"
|       <option>
|         <div>
|           <option>
|             selected=""
|             "x"
)");
}

// The adoption agency takes the option off the stack (its step 4.18.5), which finishes parsing its children then:
// the copy is the option's children at that moment, before the p moves out.
TEST(treeBuilderCopiesAnOptionTheAdoptionAgencyCloses) {
    CHECK_EQUAL(tree(u"<select><button><selectedcontent></button><b><option>x<p>y</b>z"), R"(| <html>
|   <head>
|   <body>
|     <select>
|       <button>
|         <selectedcontent>
|           "x"
|           <p>
|             "y"
|       <b>
|         <option>
|           "x"
|       <p>
|         <b>
|           "y"
|         "z"
)");
}

// In body's svg and math: elements in their namespaces, SVG's attribute names given back their case, MathML's
// definitionURL, and namespaced attributes split into prefix, local name and namespace; other names stay lowered.
TEST(treeBuilderInsertsSvgAndMathWithAdjustedAttributes) {
    CHECK_EQUAL(tree(u"<svg viewbox=a xlink:href=b xml:lang=c xmlns=d xmlns:xlink=e other=f>"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       other="f"
|       viewBox="a"
|       xlink href="b"
|       xml lang="c"
|       xmlns xlink="e"
|       xmlns xmlns="d"
)");
    CHECK_EQUAL(tree(u"<math definitionurl=g viewbox=h xlink:show=i>"), R"(| <html>
|   <head>
|   <body>
|     <math math>
|       definitionURL="g"
|       viewbox="h"
|       xlink show="i"
)");
}

// An HTML element's attributes are never adjusted.
TEST(treeBuilderLeavesHtmlAttributesAlone) {
    CHECK_EQUAL(tree(u"<div viewbox=a xlink:href=b definitionurl=c>"), R"(| <html>
|   <head>
|   <body>
|     <div>
|       definitionurl="c"
|       viewbox="a"
|       xlink:href="b"
)");
}

// A self-closing svg or math is popped at once: what follows is its sibling.
TEST(treeBuilderPopsASelfClosingSvg) {
    CHECK_EQUAL(tree(u"<svg/><math/><p>"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|     <math math>
|     <p>
)");
}

// The namespaced attribute keeps its prefix, which the printed tree does not show.
TEST(treeBuilderKeepsAForeignAttributesPrefix) {
    dom::Document document;
    html::parseDocument(u"<svg xlink:href=a xmlns=b>", document, false);
    const dom::Node* svg = document.lastChild()->lastChild()->firstChild();
    REQUIRE(svg != nullptr && svg->as<dom::Element>() != nullptr);
    const std::vector<dom::Attribute>& attributes = svg->as<dom::Element>()->attributes();
    REQUIRE(attributes.size() == 2);
    CHECK(attributes[0].prefix == std::optional(dom::LocalName::xlink));
    CHECK(attributes[0].localName == dom::LocalName::href);
    CHECK(!attributes[1].prefix.has_value());
}

// An svg start tag reconstructs the formatting elements first: the b the p's end closed opens again around it.
TEST(treeBuilderReconstructsFormattingBeforeSvg) {
    CHECK_EQUAL(tree(u"<p><b></p><svg>"), R"(| <html>
|   <head>
|   <body>
|     <p>
|       <b>
|     <b>
|       <svg svg>
)");
}

// Foreign content: text and elements inside svg stay there until its end tag; the tag's end closes it by name.
TEST(treeBuilderKeepsContentInsideSvg) {
    CHECK_EQUAL(tree(u"<svg><g>a</g></svg>b"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <svg g>
|         "a"
|     "b"
)");
}

// In foreign content a NUL becomes U+FFFD, where in body drops it.
TEST(treeBuilderReplacesNulInForeignContent) {
    std::u16string text = u"<svg>a";
    text += char16_t{0};
    text += u"b";
    CHECK_EQUAL(tree(text), "| <html>\n|   <head>\n|   <body>\n|     <svg svg>\n|       \"a\xEF\xBF\xBD" "b\"\n");
}

// Characters other than whitespace and NUL set frameset-ok to "not ok": a frameset after them is ignored.
TEST(treeBuilderForeignCharactersAndFramesetOk) {
    std::u16string nul = u"<svg> ";
    nul += char16_t{0};
    nul += u"</svg><frameset>";
    CHECK_EQUAL(tree(nul), R"(| <html>
|   <head>
|   <frameset>
)");
    CHECK_EQUAL(tree(u"<svg>x</svg><frameset>"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       "x"
)");
}

// Comments and processing instructions are inserted, a DOCTYPE ignored.
TEST(treeBuilderInsertsCommentsInForeignContent) {
    CHECK_EQUAL(tree(u"<svg><!--c--><!doctype html><?p d?>"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <!-- c -->
|       <?p d?>
)");
}

// The breakout tags pop to HTML content and go to the insertion mode; font only with color, face or size.
TEST(treeBuilderBreaksOutOfForeignContent) {
    CHECK_EQUAL(tree(u"<svg><g><p>x"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <svg g>
|     <p>
|       "x"
)");
    CHECK_EQUAL(tree(u"<svg><font><font size=1>"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <svg font>
|     <font>
|       size="1"
)");
    CHECK_EQUAL(tree(u"<svg><g></p>x"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <svg g>
|     <p>
|     "x"
)");
}

// Any other start tag: an element in the adjusted current node's namespace, SVG's names given back their case.
TEST(treeBuilderAdjustsSvgTagNames) {
    CHECK_EQUAL(tree(u"<svg><clippath><lineargradient>"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <svg clipPath>
|         <svg linearGradient>
)");
    CHECK_EQUAL(tree(u"<math><clippath viewbox=a definitionurl=b>"), R"(| <html>
|   <head>
|   <body>
|     <math math>
|       <math clippath>
|         definitionURL="b"
|         viewbox="a"
)");
}

// Self-closing pops at once; an SVG script's end tag pops it, its text never script data.
TEST(treeBuilderPopsSelfClosingForeignElements) {
    CHECK_EQUAL(tree(u"<svg><g/><script/>a<script>b<c></script>d"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <svg g>
|       <svg script>
|       "a"
|       <svg script>
|         "b"
|         <svg c>
|       "d"
)");
}

// Any other end tag: matched by name ignoring case down the stack; an HTML element there hands it to the mode.
TEST(treeBuilderEndsForeignElementsByName) {
    CHECK_EQUAL(tree(u"<svg><clipPath><g></clippath>x"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <svg clipPath>
|         <svg g>
|       "x"
)");
    CHECK_EQUAL(tree(u"<div><svg><g></div>x"), R"(| <html>
|   <head>
|   <body>
|     <div>
|       <svg svg>
|         <svg g>
|     "x"
)");
}

// Integration points: HTML resumes in SVG's foreignObject, desc and title and in a MathML text integration point
// (but for mglyph and malignmark), and in annotation-xml only with an HTML encoding, where an svg is SVG again.
TEST(treeBuilderResumesHtmlAtIntegrationPoints) {
    CHECK_EQUAL(tree(u"<svg><desc><b>x</b><g>"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <svg desc>
|         <b>
|           "x"
|         <g>
)");
    CHECK_EQUAL(tree(u"<math><mi><b>x</b><mglyph>"), R"(| <html>
|   <head>
|   <body>
|     <math math>
|       <math mi>
|         <b>
|           "x"
|         <math mglyph>
)");
    CHECK_EQUAL(tree(u"<math><annotation-xml encoding=TEXT/HTML><b>x</b></annotation-xml><annotation-xml><svg>"),
                R"(| <html>
|   <head>
|   <body>
|     <math math>
|       <math annotation-xml>
|         encoding="TEXT/HTML"
|         <b>
|           "x"
|       <math annotation-xml>
|         <svg svg>
)");
    CHECK_EQUAL(tree(u"<math><annotation-xml><b>"), R"(| <html>
|   <head>
|   <body>
|     <math math>
|       <math annotation-xml>
|     <b>
)");
}

// The tokenizer opens a CDATA section only in foreign content; in HTML the same text is a bogus comment.
TEST(treeBuilderAllowsCdataOnlyInForeignContent) {
    CHECK_EQUAL(tree(u"<svg><![CDATA[a<b]]></svg><![CDATA[c]]>"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       "a<b"
|     <!-- [CDATA[c]] -->
)");
}

// A breakout pops only to an integration point: the p stays in the desc or the mi.
TEST(treeBuilderBreaksOutToAnIntegrationPoint) {
    CHECK_EQUAL(tree(u"<svg><desc><svg><p>"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <svg desc>
|         <svg svg>
|         <p>
)");
    CHECK_EQUAL(tree(u"<math><mi><svg><p>"), R"(| <html>
|   <head>
|   <body>
|     <math math>
|       <math mi>
|         <svg svg>
|         <p>
)");
}

// The end tag's walk stops at an HTML element, even with a match above it: in body then ignores the g.
TEST(treeBuilderEndTagWalkStopsAtHtml) {
    CHECK_EQUAL(tree(u"<svg><g><foreignObject><div><svg></g>x"), R"(| <html>
|   <head>
|   <body>
|     <svg svg>
|       <svg g>
|         <svg foreignObject>
|           <div>
|             <svg svg>
|               "x"
)");
}

// Characters at an integration point go to the insertion mode, so in body drops their NUL; application/xhtml+xml
// makes annotation-xml one too.
TEST(treeBuilderCharactersAtIntegrationPoints) {
    for (std::u16string_view start :
         {u"<math><mi>", u"<svg><desc>", u"<math><annotation-xml encoding=application/xhtml+xml>"}) {
        std::u16string text(start);
        text += u"a";
        text += char16_t{0};
        text += u"b";
        const std::string printed = tree(text);
        CHECK(printed.find("\"ab\"") != std::string::npos);
    }
}

// Each of the 44 breakout start tags leaves SVG for HTML; a tag not among them stays an SVG element.
TEST(treeBuilderBreaksOutForEveryBreakoutTag) {
    for (std::string_view name :
         {"b",     "big",   "blockquote", "body",   "br",   "center", "code",  "dd", "dl",   "dt",   "div",
          "em",    "embed", "h1",         "h2",     "h3",   "h4",     "h5",    "h6", "head", "hr",   "i",
          "img",   "li",    "listing",    "menu",   "meta", "nobr",   "ol",    "p",  "pre",  "ruby", "s",
          "small", "span",  "strong",     "strike", "sub",  "sup",    "table", "tt", "u",    "ul",   "var"}) {
        const std::u16string text = u"<svg><" + std::u16string(name.begin(), name.end()) + u">";
        const std::string inSvg = "<svg " + std::string(name) + ">";
        CHECK(tree(text).find(inSvg) == std::string::npos);
    }
    CHECK(tree(u"<svg><a>").find("<svg a>") != std::string::npos);
}
