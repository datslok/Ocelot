#include "html/tree_builder.h"

#include "base/ascii.h"
#include "html/element_categories.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

// The table insertion modes (https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-intable and the rest),
// each entry in the spec's order. Parse errors are not reported yet, as in the other modes. The entries for caption,
// colgroup, col, tbody, tfoot, thead, td, th and tr come with their modes in ROADMAP.md's tree builder substeps 4b
// and 4c; until then those tags go to "anything else".

namespace html {

using dom::LocalName;

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-intable
void TreeBuilder::inTable(const Token& token) {
    switch (token.type) {
    case TokenType::comment:
        return insertComment(token);
    case TokenType::processingInstruction:
        return insertProcessingInstruction(token);
    case TokenType::doctype:
        return;
    case TokenType::startTag:
        switch (tagName) {
        case LocalName::table:
            if (!openElements.hasInScope(LocalName::table, Scope::table)) {
                return;
            }
            openElements.popUntil(LocalName::table);
            resetInsertionModeAppropriately();
            return processToken(token);
        case LocalName::style:
        case LocalName::script:
        case LocalName::template_:
            return inHead(token);
        case LocalName::input:
            if (!isHiddenInput(token)) {
                break;
            }
            insertHtmlElement(tagName, token.attributes);
            openElements.pop();
            return;
        case LocalName::form:
            if (formElement != nullptr && !parsingTemplateContents()) {
                return;
            }
            {
                dom::Element& element = insertHtmlElement(tagName, token.attributes);
                if (!parsingTemplateContents()) {
                    formElement = &element;
                }
            }
            openElements.pop();
            return;
        default:
            break;
        }
        break;
    case TokenType::endTag:
        switch (tagName) {
        case LocalName::table:
            if (openElements.hasInScope(LocalName::table, Scope::table)) {
                openElements.popUntil(LocalName::table);
                resetInsertionModeAppropriately();
            }
            return;
        case LocalName::body:
        case LocalName::caption:
        case LocalName::col:
        case LocalName::colgroup:
        case LocalName::html:
        case LocalName::tbody:
        case LocalName::td:
        case LocalName::tfoot:
        case LocalName::th:
        case LocalName::thead:
        case LocalName::tr:
            return;
        case LocalName::template_:
            return inHead(token);
        default:
            break;
        }
        break;
    case TokenType::endOfFile:
        return inBody(token);
    case TokenType::character:
        return inTableCharacters(token.data);
    }
    inTableAnythingElse(token);
}

// The first entry: with the current node a table, tbody, template, tfoot, thead or tr, "in table text" gathers the
// run, to decide at its end whether it is whitespace to keep in place or text to foster parent.
void TreeBuilder::inTableCharacters(std::u16string_view characters) {
    const dom::Element& currentNode = openElements.currentNode();
    if (causesFosterParenting(currentNode) || isHtml(currentNode, LocalName::template_)) {
        pendingTableCharacters.clear();
        originalInsertionMode = insertionMode;
        insertionMode = InsertionMode::inTableText;
        return processCharacters(characters);
    }
    inTableAnythingElseCharacters(characters);
}

// "Anything else": in body's rules with foster parenting enabled, so what they insert into a table goes before it.
void TreeBuilder::inTableAnythingElse(const Token& token) {
    fosterParenting = true;
    inBody(token);
    fosterParenting = false;
}

void TreeBuilder::inTableAnythingElseCharacters(std::u16string_view characters) {
    fosterParenting = true;
    inBodyCharacters(characters);
    fosterParenting = false;
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-intabletext: its "anything else", which ends the
// gathered run.
void TreeBuilder::inTableText(const Token& token) {
    const std::u16string pending = std::exchange(pendingTableCharacters, {});
    const bool allWhitespace =
        std::ranges::all_of(pending, [](char16_t unit) { return base::isAsciiWhitespace(char32_t{unit}); });
    if (allWhitespace) {
        insertCharacters(pending);
    } else {
        inTableAnythingElseCharacters(pending);
    }
    flushPendingText();
    insertionMode = originalInsertionMode;
    processToken(token);
}

// The two character entries: NULs are dropped, the rest gathered.
void TreeBuilder::inTableTextCharacters(std::u16string_view characters) {
    std::ranges::copy_if(characters, std::back_inserter(pendingTableCharacters),
                         [](char16_t unit) { return unit != u'\0'; });
}

// From the current node up, the first element that names a mode. Steps 4 to 8, the table's parts, come with their
// modes (substeps 4b and 4c); step 10, a template, and 13, a frameset, with substep 5; the fragment cases (steps 3,
// 14.1 and 15's context element) with substep 7.
void TreeBuilder::resetInsertionModeAppropriately() {
    // Steps 1 to 3, 16 and 17.
    for (std::size_t index = openElements.size(); index-- > 0;) {
        const bool last = index == 0;
        const dom::Element& node = openElements.at(index);
        // Steps 9, 11 and 12.
        if (isHtml(node, LocalName::table)) {
            insertionMode = InsertionMode::inTable;
            return;
        }
        if (isHtml(node, LocalName::head) && !last) {
            insertionMode = InsertionMode::inHead;
            return;
        }
        if (isHtml(node, LocalName::body)) {
            insertionMode = InsertionMode::inBody;
            return;
        }
        // Step 14.
        if (isHtml(node, LocalName::html)) {
            insertionMode = headElement == nullptr ? InsertionMode::beforeHead : InsertionMode::afterHead;
            return;
        }
        // Step 15.
        if (last) {
            insertionMode = InsertionMode::inBody;
            return;
        }
    }
}

} // namespace html
