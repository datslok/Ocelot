#include "html/tree_builder.h"

#include "base/ascii.h"
#include "encoding/bom_sniff.h"
#include "encoding/make_decoder.h"
#include "html/element_categories.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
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
            if (usesInsertionMode(TokenType::character)) {
                processCharacters(characters);
            } else {
                foreignContentCharacters(characters);
            }
            updateCdataAllowed();
            continue;
        }
        // https://html.spec.whatwg.org/multipage/parsing.html#tree-construction: pending text is flushed before any
        // token that is not a character.
        flushPendingText();
        if (token->type == TokenType::startTag || token->type == TokenType::endTag) {
            tagName = document.localNames().intern(token->name);
        }
        if (usesInsertionMode(token->type)) {
            processToken(*token);
        } else {
            foreignContent(*token);
        }
        updateCdataAllowed();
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
    case InsertionMode::inTable:
        return inTable(token);
    case InsertionMode::inTableText:
        return inTableText(token);
    case InsertionMode::inCaption:
        return inCaption(token);
    case InsertionMode::inColumnGroup:
        return inColumnGroup(token);
    case InsertionMode::inTableBody:
        return inTableBody(token);
    case InsertionMode::inRow:
        return inRow(token);
    case InsertionMode::inCell:
        return inCell(token);
    case InsertionMode::inTemplate:
        return inTemplate(token);
    case InsertionMode::afterBody:
        return afterBody(token);
    case InsertionMode::inFrameset:
        return inFrameset(token);
    case InsertionMode::afterFrameset:
        return afterFrameset(token);
    case InsertionMode::afterAfterBody:
        return afterAfterBody(token);
    case InsertionMode::afterAfterFrameset:
        return afterAfterFrameset(token);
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
    case InsertionMode::inTable:
        return inTableCharacters(characters);
    case InsertionMode::inTableText:
        return inTableTextCharacters(characters);
    // In table body's and in row's "anything else" is in table's rules, in caption's and in cell's in body's.
    case InsertionMode::inTableBody:
    case InsertionMode::inRow:
        return inTableCharacters(characters);
    // In template's characters are in body's too.
    case InsertionMode::inCaption:
    case InsertionMode::inCell:
    case InsertionMode::inTemplate:
        return inBodyCharacters(characters);
    case InsertionMode::inColumnGroup:
        return inColumnGroupCharacters(characters);
    case InsertionMode::afterBody:
        return afterBodyCharacters(characters);
    case InsertionMode::inFrameset:
    case InsertionMode::afterFrameset:
        return inFramesetCharacters(characters);
    case InsertionMode::afterAfterBody:
        return afterAfterBodyCharacters(characters);
    case InsertionMode::afterAfterFrameset:
        return afterAfterFramesetCharacters(characters);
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

// Reopens the formatting elements closed early: in "<b>1<p>2", the b inside the p. Cost: none when the newest entry is
// open, as it nearly always is; else a walk of the stack per entry reopened, as in every engine.
void TreeBuilder::reconstructActiveFormattingElements() {
    const auto isMarkerOrOpen = [&](std::size_t index) {
        const ActiveFormattingElements::Entry& entry = activeFormattingElements.at(index);
        return entry.isMarker() || openElements.contains(*entry.element);
    };
    // Steps 1 and 2.
    if (activeFormattingElements.empty() || isMarkerOrOpen(activeFormattingElements.size() - 1)) {
        return;
    }
    // Steps 3 to 6, rewind: back to the oldest entry after the last one that is a marker or open.
    std::size_t index = activeFormattingElements.size() - 1;
    while (index > 0 && !isMarkerOrOpen(index - 1)) {
        --index;
    }
    // Steps 7 to 10, advance and create: each entry from there on is replaced by a new element for its token.
    for (; index < activeFormattingElements.size(); ++index) {
        const ActiveFormattingElements::Entry& entry = activeFormattingElements.at(index);
        dom::Element& element = insertHtmlElement(entry.element->localName(), entry.attributes);
        activeFormattingElements.replace(index, element);
    }
}

bool TreeBuilder::parsingTemplateContents() const {
    return openElements.containsHtml(dom::LocalName::template_) ||
           (fragmentContextElement != nullptr && isHtml(*fragmentContextElement, dom::LocalName::template_));
}

TreeBuilder::InsertionMode TreeBuilder::currentTemplateInsertionMode() const {
    if (templateInsertionModes.empty()) {
        throw std::logic_error("TreeBuilder: no current template insertion mode");
    }
    return templateInsertionModes.back();
}

void TreeBuilder::popTemplateInsertionMode() {
    if (templateInsertionModes.empty()) {
        throw std::logic_error("TreeBuilder: popping an empty stack of template insertion modes");
    }
    templateInsertionModes.pop_back();
}

// https://html.spec.whatwg.org/multipage/parsing.html#stop-parsing: of the steps, only popping every open element
// applies before scripts, readiness and events exist. Pending text was flushed before the end-of-file token.
void TreeBuilder::stopParsing() {
    while (!openElements.empty()) {
        openElements.pop();
    }
    stopped = true;
}

namespace {

// Parsing is one task here, and the event loop performs a microtask checkpoint after each task
// (https://html.spec.whatwg.org/multipage/webappapis.html#event-loop-processing-model): the queued selectedcontent
// updates run now. The event loop takes this over with phase 7.
void endParsingTask(dom::Document& document) {
    document.microtaskQueue().performCheckpoint();
}

// The input byte stream decoded a chunk at a time, each chunk's text handed to takeText, the decoder's last characters
// after: one decoding for parsing and for view source, so both read the same text.
template <typename TakeText>
void decodeInChunks(std::span<const std::uint8_t> bytes, encoding::Encoding encoding, TakeText takeText) {
    // https://encoding.spec.whatwg.org/#decode, steps 1 and 2, drop a byte order mark; sniffing's step 1 already took
    // its encoding.
    bytes = bytes.subspan(encoding::bomSniff(bytes).length);
    const std::unique_ptr<encoding::Decoder> decoder = encoding::makeDecoder(encoding);
    std::u16string text;
    for (std::size_t offset = 0; offset < bytes.size(); offset += decodeChunkLength) {
        decoder->decode(bytes.subspan(offset, std::min(decodeChunkLength, bytes.size() - offset)), text);
        takeText(text);
        text.clear();
    }
    decoder->finish(text);
    takeText(text);
}

} // namespace

void parseDocument(std::u16string_view text, dom::Document& document, bool scripting) {
    TreeBuilder builder(document, scripting);
    builder.appendInput(text);
    builder.closeInput();
    builder.run();
    endParsingTask(document);
}

SniffedEncoding parseDocumentBytes(std::span<const std::uint8_t> bytes, dom::Document& document,
                                   const SniffOptions& options) {
    const SniffedEncoding sniffed = sniffEncoding(bytes, options);
    TreeBuilder builder(document, options.scripting);
    builder.setEncoding(sniffed.encoding, sniffed.confidence);
    decodeInChunks(bytes, sniffed.encoding, [&builder](std::u16string_view text) {
        builder.appendInput(text);
        builder.run();
    });
    builder.closeInput();
    builder.run();
    endParsingTask(document);
    return {.encoding = sniffed.encoding, .confidence = builder.encodingConfidence()};
}

std::u16string decodeDocumentBytes(std::span<const std::uint8_t> bytes, const SniffOptions& options) {
    std::u16string whole;
    decodeInChunks(bytes, sniffEncoding(bytes, options).encoding,
                   [&whole](std::u16string_view text) { whole.append(text); });
    return whole;
}

} // namespace html
