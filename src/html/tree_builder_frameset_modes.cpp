#include "html/tree_builder.h"

#include "base/ascii.h"
#include "html/element_categories.h"

#include <algorithm>
#include <iterator>
#include <string>

// The "in frameset", "after frameset" and "after after frameset" insertion modes
// (https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inframeset and the two after it), each entry in
// the spec's order: a frameset document keeps only framesets, frames, noframes, whitespace and comments. In body's
// frameset start tag, which replaces the body, is in tree_builder_body_modes.cpp. Parse errors are not reported yet,
// as in the other modes.

namespace html {

namespace {

using dom::LocalName;

// The run's whitespace characters, in order: these modes insert each whitespace character and ignore any other, one
// by one, so "a b" leaves " ".
std::u16string whitespaceOnly(std::u16string_view characters) {
    std::u16string whitespace;
    std::ranges::copy_if(characters, std::back_inserter(whitespace),
                         [](char16_t unit) { return base::isAsciiWhitespace(char32_t{unit}); });
    return whitespace;
}

} // namespace

void TreeBuilder::inFrameset(const Token& token) {
    switch (token.type) {
    case TokenType::comment:
        return insertComment(token);
    case TokenType::processingInstruction:
        return insertProcessingInstruction(token);
    case TokenType::doctype:
        return;
    case TokenType::startTag:
        switch (tagName) {
        case LocalName::html:
            return inBody(token);
        case LocalName::frameset:
            insertHtmlElement(tagName, token.attributes);
            return;
        case LocalName::frame:
            insertHtmlElement(tagName, token.attributes);
            openElements.pop();
            return;
        case LocalName::noframes:
            return inHead(token);
        default:
            return;
        }
    case TokenType::endTag:
        if (tagName != LocalName::frameset) {
            return;
        }
        // The fragment case: the html element is never popped.
        if (openElements.size() == 1) {
            return;
        }
        openElements.pop();
        // The fragment context element, null until fragment parsing, keeps the mode as is.
        if (!isHtml(openElements.currentNode(), LocalName::frameset)) {
            insertionMode = InsertionMode::afterFrameset;
        }
        return;
    case TokenType::endOfFile:
        return stopParsing();
    case TokenType::character:
        return inFramesetCharacters(token.data);
    }
}

void TreeBuilder::inFramesetCharacters(std::u16string_view characters) {
    insertCharacters(whitespaceOnly(characters));
}

void TreeBuilder::afterFrameset(const Token& token) {
    switch (token.type) {
    case TokenType::comment:
        return insertComment(token);
    case TokenType::processingInstruction:
        return insertProcessingInstruction(token);
    case TokenType::doctype:
        return;
    case TokenType::startTag:
        if (tagName == LocalName::html) {
            return inBody(token);
        }
        if (tagName == LocalName::noframes) {
            return inHead(token);
        }
        return;
    case TokenType::endTag:
        if (tagName == LocalName::html) {
            insertionMode = InsertionMode::afterAfterFrameset;
        }
        return;
    case TokenType::endOfFile:
        return stopParsing();
    case TokenType::character:
        return inFramesetCharacters(token.data);
    }
}

void TreeBuilder::afterAfterFrameset(const Token& token) {
    switch (token.type) {
    case TokenType::comment:
        return insertComment(token, InsertionLocation{.parent = &document});
    case TokenType::processingInstruction:
        return insertProcessingInstruction(token, InsertionLocation{.parent = &document});
    case TokenType::doctype:
        return inBody(token);
    case TokenType::startTag:
        if (tagName == LocalName::html) {
            return inBody(token);
        }
        if (tagName == LocalName::noframes) {
            return inHead(token);
        }
        return;
    case TokenType::endOfFile:
        return stopParsing();
    case TokenType::endTag:
        return;
    case TokenType::character:
        return afterAfterFramesetCharacters(token.data);
    }
}

// Whitespace by in body's rules, anything else ignored.
void TreeBuilder::afterAfterFramesetCharacters(std::u16string_view characters) {
    inBodyCharacters(whitespaceOnly(characters));
}

} // namespace html
