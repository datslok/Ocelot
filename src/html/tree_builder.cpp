#include "html/tree_builder.h"

#include "base/ascii.h"
#include "html/element_categories.h"

#include <utility>

namespace html {

bool TreeBuilder::run() {
    while (!stopped) {
        const Token* token = tokenizer.nextToken();
        if (token == nullptr) {
            return false;
        }
        const bool dropNewline = std::exchange(skipNextNewline, false);
        if (token->type == TokenType::character) {
            std::u16string_view characters = token->data;
            if (dropNewline && characters.starts_with(u'\n')) {
                characters.remove_prefix(1);
            }
            processCharacters(characters);
            continue;
        }
        // https://html.spec.whatwg.org/multipage/parsing.html#tree-construction: pending text is flushed before any
        // token that is not a character.
        flushPendingText();
        if (token->type == TokenType::startTag || token->type == TokenType::endTag) {
            tagName = document.localNames().intern(token->name);
        }
        processToken(*token);
    }
    return true;
}

void TreeBuilder::processToken(const Token& token) {
    switch (insertionMode) {
    case InsertionMode::initial:
        return initial(token);
    case InsertionMode::beforeHtml:
        return beforeHtml(token);
    case InsertionMode::beforeHead:
        return beforeHead(token);
    case InsertionMode::inHead:
        return inHead(token);
    case InsertionMode::inHeadNoscript:
        return inHeadNoscript(token);
    case InsertionMode::afterHead:
        return afterHead(token);
    case InsertionMode::inBody:
        return inBody(token);
    case InsertionMode::text:
        return text(token);
    case InsertionMode::afterBody:
        return afterBody(token);
    case InsertionMode::afterAfterBody:
        return afterAfterBody(token);
    }
}

void TreeBuilder::processCharacters(std::u16string_view characters) {
    if (characters.empty()) {
        return;
    }
    switch (insertionMode) {
    case InsertionMode::initial:
        return initialCharacters(characters);
    case InsertionMode::beforeHtml:
        return beforeHtmlCharacters(characters);
    case InsertionMode::beforeHead:
        return beforeHeadCharacters(characters);
    case InsertionMode::inHead:
        return inHeadCharacters(characters);
    case InsertionMode::inHeadNoscript:
        return inHeadNoscriptCharacters(characters);
    case InsertionMode::afterHead:
        return afterHeadCharacters(characters);
    case InsertionMode::inBody:
        return inBodyCharacters(characters);
    case InsertionMode::text:
        return insertCharacters(characters);
    case InsertionMode::afterBody:
        return afterBodyCharacters(characters);
    case InsertionMode::afterAfterBody:
        return afterAfterBodyCharacters(characters);
    }
}

std::size_t TreeBuilder::leadingWhitespace(std::u16string_view characters) {
    std::size_t length = 0;
    while (length < characters.size() && base::isAsciiWhitespace(char32_t{characters[length]})) {
        ++length;
    }
    return length;
}

void TreeBuilder::parseTextElement(const Token& token, State tokenizerState) {
    // Steps 1 to 4.
    insertHtmlElement(tagName, token.attributes);
    tokenizer.switchTo(tokenizerState);
    originalInsertionMode = insertionMode;
    insertionMode = InsertionMode::text;
}

void TreeBuilder::generateImpliedEndTags(std::optional<dom::LocalName> except) {
    while (hasImpliedEndTag(openElements.currentNode()) && !(except && isHtml(openElements.currentNode(), *except))) {
        openElements.pop();
    }
}

void TreeBuilder::generateAllImpliedEndTagsThoroughly() {
    while (hasImpliedEndTagThoroughly(openElements.currentNode())) {
        openElements.pop();
    }
}

void TreeBuilder::closePElement() {
    // Steps 1 to 3; step 2's parse error, when the current node is not a p, is not reported yet.
    generateImpliedEndTags(dom::LocalName::p);
    openElements.popUntil(dom::LocalName::p);
}

// "If the stack of open elements has a p element in button scope, then close a p element": the step that opens many
// of in body's start tags.
void TreeBuilder::closePElementInButtonScope() {
    if (openElements.hasInScope(dom::LocalName::p, Scope::button)) {
        closePElement();
    }
}

// The list of active formatting elements comes with ROADMAP.md's tree builder substep 3; until then it is always
// empty, and reconstructing an empty list does nothing (the spec's step 1).
void TreeBuilder::reconstructActiveFormattingElements() {}

bool TreeBuilder::parsingTemplateContents() const {
    return openElements.containsHtml(dom::LocalName::template_);
}

// https://html.spec.whatwg.org/multipage/parsing.html#stop-parsing: of the steps, only popping every open element
// applies before scripts, readiness and events exist. Pending text was flushed before the end-of-file token.
void TreeBuilder::stopParsing() {
    while (!openElements.empty()) {
        openElements.pop();
    }
    stopped = true;
}

void parseDocument(std::u16string_view text, dom::Document& document, bool scripting) {
    TreeBuilder builder(document, scripting);
    builder.appendInput(text);
    builder.closeInput();
    builder.run();
}

} // namespace html
