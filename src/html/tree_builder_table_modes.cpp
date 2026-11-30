#include "html/tree_builder.h"

#include "base/ascii.h"
#include "html/element_categories.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

// The table insertion modes (https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-intable and the rest),
// each entry in the spec's order. Parse errors are not reported yet, as in the other modes. The entries for caption,
// colgroup and col come with their modes in ROADMAP.md's tree builder substep 4c; until then those tags go to
// "anything else".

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
        case LocalName::tbody:
        case LocalName::tfoot:
        case LocalName::thead:
            clearStackBackTo({LocalName::table, LocalName::template_, LocalName::html});
            insertHtmlElement(tagName, token.attributes);
            insertionMode = InsertionMode::inTableBody;
            return;
        case LocalName::td:
        case LocalName::th:
        case LocalName::tr:
            clearStackBackTo({LocalName::table, LocalName::template_, LocalName::html});
            insertHtmlElement(LocalName::tbody);
            insertionMode = InsertionMode::inTableBody;
            return processToken(token);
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

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-intbody
void TreeBuilder::inTableBody(const Token& token) {
    if (token.type == TokenType::startTag) {
        switch (tagName) {
        case LocalName::tr:
            clearStackBackToTableBodyContext();
            insertHtmlElement(tagName, token.attributes);
            insertionMode = InsertionMode::inRow;
            return;
        case LocalName::th:
        case LocalName::td:
            clearStackBackToTableBodyContext();
            insertHtmlElement(LocalName::tr);
            insertionMode = InsertionMode::inRow;
            return processToken(token);
        case LocalName::caption:
        case LocalName::col:
        case LocalName::colgroup:
        case LocalName::tbody:
        case LocalName::tfoot:
        case LocalName::thead:
            return inTableBodyEndSection(token);
        default:
            break;
        }
    }
    if (token.type == TokenType::endTag) {
        switch (tagName) {
        case LocalName::tbody:
        case LocalName::tfoot:
        case LocalName::thead:
            if (!openElements.hasInScope(tagName, Scope::table)) {
                return;
            }
            clearStackBackToTableBodyContext();
            openElements.pop();
            insertionMode = InsertionMode::inTable;
            return;
        case LocalName::table:
            return inTableBodyEndSection(token);
        case LocalName::body:
        case LocalName::caption:
        case LocalName::col:
        case LocalName::colgroup:
        case LocalName::html:
        case LocalName::td:
        case LocalName::th:
        case LocalName::tr:
            return;
        default:
            break;
        }
    }
    // Anything else.
    inTable(token);
}

// The caption, col, colgroup, tbody, tfoot and thead start tag and table end tag entry: the open section closes and
// the table takes the token.
void TreeBuilder::inTableBodyEndSection(const Token& token) {
    if (!openElements.hasInScope(LocalName::tbody, Scope::table) &&
        !openElements.hasInScope(LocalName::thead, Scope::table) &&
        !openElements.hasInScope(LocalName::tfoot, Scope::table)) {
        return;
    }
    clearStackBackToTableBodyContext();
    openElements.pop();
    insertionMode = InsertionMode::inTable;
    processToken(token);
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-intr
void TreeBuilder::inRow(const Token& token) {
    if (token.type == TokenType::startTag) {
        switch (tagName) {
        case LocalName::th:
        case LocalName::td:
            clearStackBackTo({LocalName::tr, LocalName::template_, LocalName::html});
            insertHtmlElement(tagName, token.attributes);
            insertionMode = InsertionMode::inCell;
            activeFormattingElements.pushMarker();
            return;
        case LocalName::caption:
        case LocalName::col:
        case LocalName::colgroup:
        case LocalName::tbody:
        case LocalName::tfoot:
        case LocalName::thead:
        case LocalName::tr:
            return inRowEndRow(token);
        default:
            break;
        }
    }
    if (token.type == TokenType::endTag) {
        switch (tagName) {
        case LocalName::tr:
            if (!openElements.hasInScope(LocalName::tr, Scope::table)) {
                return;
            }
            clearStackBackTo({LocalName::tr, LocalName::template_, LocalName::html});
            openElements.pop();
            insertionMode = InsertionMode::inTableBody;
            return;
        case LocalName::table:
            return inRowEndRow(token);
        case LocalName::tbody:
        case LocalName::tfoot:
        case LocalName::thead:
            if (!openElements.hasInScope(tagName, Scope::table)) {
                return;
            }
            return inRowEndRow(token);
        case LocalName::body:
        case LocalName::caption:
        case LocalName::col:
        case LocalName::colgroup:
        case LocalName::html:
        case LocalName::td:
        case LocalName::th:
            return;
        default:
            break;
        }
    }
    // Anything else.
    inTable(token);
}

// The entries that end the row and hand the token to in table body: the row closes if one is in table scope.
void TreeBuilder::inRowEndRow(const Token& token) {
    if (!openElements.hasInScope(LocalName::tr, Scope::table)) {
        return;
    }
    clearStackBackTo({LocalName::tr, LocalName::template_, LocalName::html});
    openElements.pop();
    insertionMode = InsertionMode::inTableBody;
    processToken(token);
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-intd
void TreeBuilder::inCell(const Token& token) {
    if (token.type == TokenType::startTag) {
        switch (tagName) {
        case LocalName::caption:
        case LocalName::col:
        case LocalName::colgroup:
        case LocalName::tbody:
        case LocalName::td:
        case LocalName::tfoot:
        case LocalName::th:
        case LocalName::thead:
        case LocalName::tr:
            // The spec asserts a td or th in table scope here.
            if (!hasCellInTableScope()) {
                return;
            }
            closeTheCell();
            return processToken(token);
        default:
            break;
        }
    }
    if (token.type == TokenType::endTag) {
        switch (tagName) {
        case LocalName::td:
        case LocalName::th:
            if (!openElements.hasInScope(tagName, Scope::table)) {
                return;
            }
            generateImpliedEndTags();
            openElements.popUntil(tagName);
            activeFormattingElements.clearToLastMarker();
            insertionMode = InsertionMode::inRow;
            return;
        case LocalName::body:
        case LocalName::caption:
        case LocalName::col:
        case LocalName::colgroup:
        case LocalName::html:
            return;
        case LocalName::table:
        case LocalName::tbody:
        case LocalName::tfoot:
        case LocalName::thead:
        case LocalName::tr:
            if (!openElements.hasInScope(tagName, Scope::table) || !hasCellInTableScope()) {
                return;
            }
            closeTheCell();
            return processToken(token);
        default:
            break;
        }
    }
    // Anything else.
    inBody(token);
}

// The spec's "close the cell" may assume a cell is open ("cannot have neither"): checked before each call anyway, so
// that a state the spec rules out, or one a later substep would have prevented, never pops the whole stack.
bool TreeBuilder::hasCellInTableScope() const {
    return openElements.hasInScope(LocalName::td, Scope::table) || openElements.hasInScope(LocalName::th, Scope::table);
}

void TreeBuilder::closeTheCell() {
    // Steps 1 to 5; step 2 is only a parse error.
    generateImpliedEndTags();
    while (!isHtml(openElements.currentNode(), LocalName::td) && !isHtml(openElements.currentNode(), LocalName::th)) {
        openElements.pop();
    }
    openElements.pop();
    activeFormattingElements.clearToLastMarker();
    insertionMode = InsertionMode::inRow;
}

void TreeBuilder::clearStackBackTo(std::initializer_list<LocalName> localNames) {
    while (!std::ranges::any_of(localNames,
                                [&](LocalName localName) { return isHtml(openElements.currentNode(), localName); })) {
        openElements.pop();
    }
}

void TreeBuilder::clearStackBackToTableBodyContext() {
    clearStackBackTo({LocalName::tbody, LocalName::tfoot, LocalName::thead, LocalName::template_, LocalName::html});
}

// From the current node up, the first element that names a mode. Steps 7 and 8, caption and colgroup, come with
// their modes (substep 4c); step 10, a template, and 13, a frameset, with substep 5; the fragment cases (steps 3,
// 14.1 and 15's context element) with substep 7.
void TreeBuilder::resetInsertionModeAppropriately() {
    // Steps 1 to 3, 16 and 17.
    for (std::size_t index = openElements.size(); index-- > 0;) {
        const bool last = index == 0;
        const dom::Element& node = openElements.at(index);
        // Steps 4 to 6.
        if ((isHtml(node, LocalName::td) || isHtml(node, LocalName::th)) && !last) {
            insertionMode = InsertionMode::inCell;
            return;
        }
        if (isHtml(node, LocalName::tr)) {
            insertionMode = InsertionMode::inRow;
            return;
        }
        if (isHtml(node, LocalName::tbody) || isHtml(node, LocalName::thead) || isHtml(node, LocalName::tfoot)) {
            insertionMode = InsertionMode::inTableBody;
            return;
        }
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
