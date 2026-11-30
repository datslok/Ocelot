#include "html/tree_builder.h"

// The "in template" insertion mode (https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-intemplate),
// each entry in the spec's order: a template's first start tag picks the mode its contents are parsed in, as a table,
// a column group, a table body, a row or a body. In head's template start and end tags are in
// tree_builder_head_modes.cpp. Parse errors are not reported yet, as in the other modes.

namespace html {

using dom::LocalName;

void TreeBuilder::inTemplate(const Token& token) {
    switch (token.type) {
    case TokenType::character:
    case TokenType::comment:
    case TokenType::processingInstruction:
    case TokenType::doctype:
        return inBody(token);
    case TokenType::startTag:
        return inTemplateStartTag(token);
    case TokenType::endTag:
        if (tagName == LocalName::template_) {
            return inHead(token);
        }
        return;
    case TokenType::endOfFile:
        // The fragment case.
        if (!openElements.containsHtml(LocalName::template_)) {
            return stopParsing();
        }
        openElements.popUntil(LocalName::template_);
        activeFormattingElements.clearToLastMarker();
        popTemplateInsertionMode();
        resetInsertionModeAppropriately();
        return processToken(token);
    }
}

void TreeBuilder::inTemplateStartTag(const Token& token) {
    switch (tagName) {
    case LocalName::base:
    case LocalName::basefont:
    case LocalName::bgsound:
    case LocalName::link:
    case LocalName::meta:
    case LocalName::noframes:
    case LocalName::script:
    case LocalName::style:
    case LocalName::template_:
    case LocalName::title:
        return inHead(token);
    case LocalName::caption:
    case LocalName::colgroup:
    case LocalName::tbody:
    case LocalName::tfoot:
    case LocalName::thead:
        return switchTemplateInsertionMode(InsertionMode::inTable, token);
    case LocalName::col:
        return switchTemplateInsertionMode(InsertionMode::inColumnGroup, token);
    case LocalName::tr:
        return switchTemplateInsertionMode(InsertionMode::inTableBody, token);
    case LocalName::td:
    case LocalName::th:
        return switchTemplateInsertionMode(InsertionMode::inRow, token);
    default:
        return switchTemplateInsertionMode(InsertionMode::inBody, token);
    }
}

// "Pop the current template insertion mode off the stack of template insertion modes. Push mode onto the stack of
// template insertion modes so that it is the new current template insertion mode. Switch the insertion mode to mode,
// and reprocess the token."
void TreeBuilder::switchTemplateInsertionMode(InsertionMode mode, const Token& token) {
    popTemplateInsertionMode();
    templateInsertionModes.push_back(mode);
    insertionMode = mode;
    processToken(token);
}

} // namespace html
