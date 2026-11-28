#include "html/tokenizer.h"

#include "base/ascii.h"
#include "base/utf16.h"

namespace html {

namespace {

// The end-of-file character: past every code point, so no state's character matches it.
constexpr char32_t endOfFileCharacter = 0x110000;
constexpr char32_t replacementCharacter = 0xFFFD;

// Tab, LF, FF and space, the spec's whitespace in the tokenizer: base's adds CR, which preprocessing has removed.
bool isWhitespace(char32_t character) {
    return base::isAsciiWhitespace(character);
}

// https://infra.spec.whatwg.org/#noncharacter
bool isNoncharacter(char32_t codePoint) {
    return (codePoint >= 0xFDD0 && codePoint <= 0xFDEF) || (codePoint & 0xFFFE) == 0xFFFE;
}

// https://infra.spec.whatwg.org/#control, less ASCII whitespace and NUL, as the input stream's errors name them.
bool isReportedControl(char32_t codePoint) {
    const bool control = codePoint <= 0x1F || (codePoint >= 0x7F && codePoint <= 0x9F);
    return control && codePoint != 0 && !isWhitespace(codePoint);
}

bool equalsIgnoringAsciiCase(std::u16string_view text, std::u16string_view word) {
    if (text.size() != word.size()) {
        return false;
    }
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (base::asciiLower(char32_t{text[index]}) != base::asciiLower(char32_t{word[index]})) {
            return false;
        }
    }
    return true;
}

} // namespace

const Token* Tokenizer::nextToken() {
    if (charactersHandedOut) {
        characters.data.clear();
        charactersHandedOut = false;
    }
    if (!currentEmitted && !endOfFileEmitted) {
        // Every token before the current character has been handed out: nothing reads that text again.
        input.dropText(currentOffset);
        run();
    }
    if (!characters.data.empty()) {
        charactersHandedOut = true;
        return &characters;
    }
    if (currentEmitted) {
        currentEmitted = false;
        return &current;
    }
    if (endOfFileEmitted) {
        return &endOfFile;
    }
    return nullptr;
}

void Tokenizer::run() {
    needsInput = false;
    while (!currentEmitted && !endOfFileEmitted) {
        if (state == State::markupDeclarationOpen) {
            if (!markupDeclarationOpenState()) {
                return;
            }
            continue;
        }
        if (!consumeNext()) {
            return;
        }
        step(currentCharacter);
        if (needsInput) {
            return;
        }
    }
}

bool Tokenizer::consumeNext() {
    if (reconsume) {
        reconsume = false;
        return true;
    }
    currentOffset = input.offset();
    if (!input.hasNext()) {
        if (!input.closed()) {
            return false;
        }
        currentCharacter = endOfFileCharacter;
        return true;
    }
    currentCharacter = input.consume();
    reportInputStreamErrors(currentCharacter, currentOffset);
    return true;
}

// https://html.spec.whatwg.org/multipage/parsing.html#preprocessing-the-input-stream: reported once per character,
// when a state first reads it (consumed, or looked at ahead), so they come in the input's order among the tokenizer's
// own.
void Tokenizer::reportInputStreamErrors(char32_t codePoint, std::size_t offset) {
    if (!errorReporter || offset < checkedUpTo) {
        return;
    }
    checkedUpTo = offset + 1;
    if (base::isSurrogate(codePoint)) {
        errorAt(ParseError::surrogateInInputStream, offset);
    } else if (isNoncharacter(codePoint)) {
        errorAt(ParseError::noncharacterInInputStream, offset);
    } else if (isReportedControl(codePoint)) {
        errorAt(ParseError::controlCharacterInInputStream, offset);
    }
}

void Tokenizer::step(char32_t character) {
    switch (state) {
    case State::data:
        return dataState(character);
    case State::tagOpen:
        return tagOpenState(character);
    case State::endTagOpen:
        return endTagOpenState(character);
    case State::tagName:
        return tagNameState(character);
    case State::beforeAttributeName:
        return beforeAttributeNameState(character);
    case State::attributeName:
        return attributeNameState(character);
    case State::afterAttributeName:
        return afterAttributeNameState(character);
    case State::beforeAttributeValue:
        return beforeAttributeValueState(character);
    case State::attributeValueDoubleQuoted:
        return attributeValueQuotedState(character, '"');
    case State::attributeValueSingleQuoted:
        return attributeValueQuotedState(character, '\'');
    case State::attributeValueUnquoted:
        return attributeValueUnquotedState(character);
    case State::afterAttributeValueQuoted:
        return afterAttributeValueQuotedState(character);
    case State::selfClosingStartTag:
        return selfClosingStartTagState(character);
    case State::bogusComment:
        return bogusCommentState(character);
    case State::markupDeclarationOpen:
        // run() reads ahead for it before consuming anything.
        return;
    case State::commentStart:
        return commentStartState(character);
    case State::commentStartDash:
        return commentStartDashState(character);
    case State::comment:
        return commentState(character);
    case State::commentLessThanSign:
        return commentLessThanSignState(character);
    case State::commentLessThanSignBang:
        return commentLessThanSignBangState(character);
    case State::commentLessThanSignBangDash:
        return commentLessThanSignBangDashState(character);
    case State::commentLessThanSignBangDashDash:
        return commentLessThanSignBangDashDashState(character);
    case State::commentEndDash:
        return commentEndDashState(character);
    case State::commentEnd:
        return commentEndState(character);
    case State::commentEndBang:
        return commentEndBangState(character);
    case State::doctype:
        return doctypeState(character);
    case State::beforeDoctypeName:
        return beforeDoctypeNameState(character);
    case State::doctypeName:
        return doctypeNameState(character);
    case State::afterDoctypeName:
        return afterDoctypeNameState(character);
    case State::afterDoctypePublicKeyword:
        return afterDoctypeKeywordState(character, true);
    case State::beforeDoctypePublicIdentifier:
        return beforeDoctypeIdentifierState(character, true);
    case State::doctypePublicIdentifierDoubleQuoted:
        return doctypeIdentifierQuotedState(character, '"', true);
    case State::doctypePublicIdentifierSingleQuoted:
        return doctypeIdentifierQuotedState(character, '\'', true);
    case State::afterDoctypePublicIdentifier:
        return afterDoctypePublicIdentifierState(character);
    case State::betweenDoctypePublicAndSystemIdentifiers:
        return betweenDoctypePublicAndSystemIdentifiersState(character);
    case State::afterDoctypeSystemKeyword:
        return afterDoctypeKeywordState(character, false);
    case State::beforeDoctypeSystemIdentifier:
        return beforeDoctypeIdentifierState(character, false);
    case State::doctypeSystemIdentifierDoubleQuoted:
        return doctypeIdentifierQuotedState(character, '"', false);
    case State::doctypeSystemIdentifierSingleQuoted:
        return doctypeIdentifierQuotedState(character, '\'', false);
    case State::afterDoctypeSystemIdentifier:
        return afterDoctypeSystemIdentifierState(character);
    case State::bogusDoctype:
        return bogusDoctypeState(character);
    case State::processingInstructionOpen:
        return processingInstructionOpenState(character);
    case State::processingInstructionTarget:
        return processingInstructionTargetState(character);
    case State::afterProcessingInstructionTarget:
        return afterProcessingInstructionTargetState(character);
    case State::processingInstructionData:
        return processingInstructionDataState(character);
    case State::processingInstructionQuestionable:
        return processingInstructionQuestionableState(character);
    }
}

void Tokenizer::error(ParseError parseError) {
    errorAt(parseError, currentOffset);
}

void Tokenizer::errorAt(ParseError parseError, std::size_t offset) {
    if (errorReporter) {
        errorReporter(parseError, input.positionOf(offset));
    }
}

void Tokenizer::emitCharacter(char32_t character) {
    appendTo(characters.data, character);
}

// https://html.spec.whatwg.org/multipage/parsing.html#tokenization: an end tag with attributes or a trailing solidus
// is an error when it is emitted.
void Tokenizer::emitCurrentToken() {
    if (current.type == TokenType::endTag) {
        if (!current.attributes.empty()) {
            error(ParseError::endTagWithAttributes);
        }
        if (current.selfClosing) {
            error(ParseError::endTagWithTrailingSolidus);
        }
    }
    currentEmitted = true;
}

void Tokenizer::emitEndOfFile() {
    endOfFileEmitted = true;
}

void Tokenizer::reconsumeIn(State newState) {
    state = newState;
    reconsume = true;
}

void Tokenizer::waitForInput() {
    reconsume = true;
    needsInput = true;
}

void Tokenizer::startTag(TokenType type) {
    current.reset(type);
    currentAttribute = nullptr;
}

void Tokenizer::startAttribute() {
    current.attributes.emplace_back();
    currentAttribute = &current.attributes.back();
}

// https://html.spec.whatwg.org/multipage/parsing.html#attribute-name-state: on leaving it, a name the token already
// has is a duplicate-attribute error and the new attribute is removed; it stays the current attribute, so its value
// is read into the copy kept aside and dropped.
void Tokenizer::leaveAttributeName() {
    if (currentAttribute == &duplicateAttribute) {
        return;
    }
    const std::size_t last = current.attributes.size() - 1;
    for (std::size_t index = 0; index < last; ++index) {
        if (current.attributes[index].name == currentAttribute->name) {
            error(ParseError::duplicateAttribute);
            duplicateAttribute = std::move(current.attributes.back());
            current.attributes.pop_back();
            currentAttribute = &duplicateAttribute;
            return;
        }
    }
}

void Tokenizer::appendToAttributeName(char32_t character) {
    appendTo(currentAttribute->name, character);
}

void Tokenizer::appendToAttributeValue(char32_t character) {
    appendTo(currentAttribute->value, character);
}

void Tokenizer::appendTo(std::u16string& text, char32_t character) {
    base::appendUtf16(character, text);
}

void Tokenizer::startComment(std::u16string_view data) {
    current.reset(TokenType::comment);
    current.data = data;
}

void Tokenizer::startDoctype() {
    current.reset(TokenType::doctype);
}

// https://html.spec.whatwg.org/multipage/parsing.html#convert-the-temporary-buffer-to-a-comment
void Tokenizer::convertTemporaryBufferToComment() {
    startComment(u"?");
    current.data += temporaryBuffer;
}

// 13.2.5.1 https://html.spec.whatwg.org/multipage/parsing.html#data-state
void Tokenizer::dataState(char32_t character) {
    switch (character) {
    // '&' goes to the character reference state with substep 2 (ROADMAP.md); until then it is text.
    case '<':
        state = State::tagOpen;
        return;
    case 0:
        error(ParseError::unexpectedNullCharacter);
        emitCharacter(character);
        return;
    case endOfFileCharacter:
        emitEndOfFile();
        return;
    default:
        emitCharacter(character);
        return;
    }
}

// 13.2.5.6 https://html.spec.whatwg.org/multipage/parsing.html#tag-open-state
void Tokenizer::tagOpenState(char32_t character) {
    if (character == '!') {
        state = State::markupDeclarationOpen;
    } else if (character == '/') {
        state = State::endTagOpen;
    } else if (base::isAsciiAlpha(character)) {
        startTag(TokenType::startTag);
        reconsumeIn(State::tagName);
    } else if (character == '?') {
        temporaryBuffer.clear();
        state = State::processingInstructionOpen;
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofBeforeTagName);
        emitCharacter('<');
        emitEndOfFile();
    } else {
        error(ParseError::invalidFirstCharacterOfTagName);
        emitCharacter('<');
        reconsumeIn(State::data);
    }
}

// 13.2.5.7 https://html.spec.whatwg.org/multipage/parsing.html#end-tag-open-state
void Tokenizer::endTagOpenState(char32_t character) {
    if (base::isAsciiAlpha(character)) {
        startTag(TokenType::endTag);
        reconsumeIn(State::tagName);
    } else if (character == '>') {
        error(ParseError::missingEndTagName);
        state = State::data;
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofBeforeTagName);
        emitCharacter('<');
        emitCharacter('/');
        emitEndOfFile();
    } else {
        error(ParseError::invalidFirstCharacterOfTagName);
        startComment(u"");
        reconsumeIn(State::bogusComment);
    }
}

// 13.2.5.8 https://html.spec.whatwg.org/multipage/parsing.html#tag-name-state
void Tokenizer::tagNameState(char32_t character) {
    if (isWhitespace(character)) {
        state = State::beforeAttributeName;
    } else if (character == '/') {
        state = State::selfClosingStartTag;
    } else if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (base::isAsciiUpperAlpha(character)) {
        appendTo(current.name, base::asciiLower(character));
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
        appendTo(current.name, replacementCharacter);
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInTag);
        emitEndOfFile();
    } else {
        appendTo(current.name, character);
    }
}

// 13.2.5.32 https://html.spec.whatwg.org/multipage/parsing.html#before-attribute-name-state
void Tokenizer::beforeAttributeNameState(char32_t character) {
    if (isWhitespace(character)) {
        return;
    }
    if (character == '/' || character == '>' || character == endOfFileCharacter) {
        reconsumeIn(State::afterAttributeName);
    } else if (character == '=') {
        error(ParseError::unexpectedEqualsSignBeforeAttributeName);
        startAttribute();
        appendToAttributeName(character);
        state = State::attributeName;
    } else {
        startAttribute();
        reconsumeIn(State::attributeName);
    }
}

// 13.2.5.33 https://html.spec.whatwg.org/multipage/parsing.html#attribute-name-state
void Tokenizer::attributeNameState(char32_t character) {
    if (isWhitespace(character) || character == '/' || character == '>' || character == endOfFileCharacter) {
        leaveAttributeName();
        reconsumeIn(State::afterAttributeName);
    } else if (character == '=') {
        leaveAttributeName();
        state = State::beforeAttributeValue;
    } else if (base::isAsciiUpperAlpha(character)) {
        appendToAttributeName(base::asciiLower(character));
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
        appendToAttributeName(replacementCharacter);
    } else {
        if (character == '"' || character == '\'' || character == '<') {
            error(ParseError::unexpectedCharacterInAttributeName);
        }
        appendToAttributeName(character);
    }
}

// 13.2.5.34 https://html.spec.whatwg.org/multipage/parsing.html#after-attribute-name-state
void Tokenizer::afterAttributeNameState(char32_t character) {
    if (isWhitespace(character)) {
        return;
    }
    if (character == '/') {
        state = State::selfClosingStartTag;
    } else if (character == '=') {
        state = State::beforeAttributeValue;
    } else if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInTag);
        emitEndOfFile();
    } else {
        startAttribute();
        reconsumeIn(State::attributeName);
    }
}

// 13.2.5.35 https://html.spec.whatwg.org/multipage/parsing.html#before-attribute-value-state
void Tokenizer::beforeAttributeValueState(char32_t character) {
    if (isWhitespace(character)) {
        return;
    }
    if (character == '"') {
        state = State::attributeValueDoubleQuoted;
    } else if (character == '\'') {
        state = State::attributeValueSingleQuoted;
    } else if (character == '>') {
        error(ParseError::missingAttributeValue);
        state = State::data;
        emitCurrentToken();
    } else {
        reconsumeIn(State::attributeValueUnquoted);
    }
}

// 13.2.5.36 and 13.2.5.37 https://html.spec.whatwg.org/multipage/parsing.html#attribute-value-(double-quoted)-state,
// the same but for the quote. '&' starts a character reference with substep 2; until then it is text.
void Tokenizer::attributeValueQuotedState(char32_t character, char32_t quote) {
    if (character == quote) {
        state = State::afterAttributeValueQuoted;
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
        appendToAttributeValue(replacementCharacter);
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInTag);
        emitEndOfFile();
    } else {
        appendToAttributeValue(character);
    }
}

// 13.2.5.38 https://html.spec.whatwg.org/multipage/parsing.html#attribute-value-(unquoted)-state. '&' as in the
// quoted states.
void Tokenizer::attributeValueUnquotedState(char32_t character) {
    if (isWhitespace(character)) {
        state = State::beforeAttributeName;
    } else if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
        appendToAttributeValue(replacementCharacter);
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInTag);
        emitEndOfFile();
    } else {
        if (character == '"' || character == '\'' || character == '<' || character == '=' || character == '`') {
            error(ParseError::unexpectedCharacterInUnquotedAttributeValue);
        }
        appendToAttributeValue(character);
    }
}

// 13.2.5.39 https://html.spec.whatwg.org/multipage/parsing.html#after-attribute-value-(quoted)-state
void Tokenizer::afterAttributeValueQuotedState(char32_t character) {
    if (isWhitespace(character)) {
        state = State::beforeAttributeName;
    } else if (character == '/') {
        state = State::selfClosingStartTag;
    } else if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInTag);
        emitEndOfFile();
    } else {
        error(ParseError::missingWhitespaceBetweenAttributes);
        reconsumeIn(State::beforeAttributeName);
    }
}

// 13.2.5.40 https://html.spec.whatwg.org/multipage/parsing.html#self-closing-start-tag-state
void Tokenizer::selfClosingStartTagState(char32_t character) {
    if (character == '>') {
        current.selfClosing = true;
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInTag);
        emitEndOfFile();
    } else {
        error(ParseError::unexpectedSolidusInTag);
        reconsumeIn(State::beforeAttributeName);
    }
}

// 13.2.5.41 https://html.spec.whatwg.org/multipage/parsing.html#bogus-comment-state
void Tokenizer::bogusCommentState(char32_t character) {
    if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        emitCurrentToken();
        emitEndOfFile();
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
        appendTo(current.data, replacementCharacter);
    } else {
        appendTo(current.data, character);
    }
}

// 13.2.5.42 https://html.spec.whatwg.org/multipage/parsing.html#markup-declaration-open-state. It reads the next
// characters without consuming them: the first one's input stream errors come before its own, and its errors are
// placed as html5lib's tests place them, incorrectly-opened-comment at the next character, cdata-in-html-content at
// the last of "[CDATA[".
bool Tokenizer::markupDeclarationOpenState() {
    if (input.hasNext()) {
        reportInputStreamErrors(input.peek(), input.offset());
    }
    const Lookahead comment = input.lookahead(u"--", false);
    const Lookahead doctypeWord = input.lookahead(u"DOCTYPE", true);
    const Lookahead cdata = input.lookahead(u"[CDATA[", false);
    if (comment == Lookahead::match) {
        input.skip(2);
        startComment(u"");
        state = State::commentStart;
    } else if (doctypeWord == Lookahead::match) {
        input.skip(7);
        state = State::doctype;
    } else if (cdata == Lookahead::match) {
        // CDATA sections open only in foreign content (an adjusted current node outside the HTML namespace): the
        // tree builder tells, with substep 3. Until then, always HTML content.
        input.skip(7);
        errorAt(ParseError::cdataInHtmlContent, input.offset() - 1);
        startComment(u"[CDATA[");
        state = State::bogusComment;
    } else if (comment == Lookahead::needMore || doctypeWord == Lookahead::needMore || cdata == Lookahead::needMore) {
        return false;
    } else {
        errorAt(ParseError::incorrectlyOpenedComment, input.offset());
        startComment(u"");
        state = State::bogusComment;
    }
    return true;
}

// 13.2.5.43 https://html.spec.whatwg.org/multipage/parsing.html#comment-start-state
void Tokenizer::commentStartState(char32_t character) {
    if (character == '-') {
        state = State::commentStartDash;
    } else if (character == '>') {
        error(ParseError::abruptClosingOfEmptyComment);
        state = State::data;
        emitCurrentToken();
    } else {
        reconsumeIn(State::comment);
    }
}

// 13.2.5.44 https://html.spec.whatwg.org/multipage/parsing.html#comment-start-dash-state
void Tokenizer::commentStartDashState(char32_t character) {
    if (character == '-') {
        state = State::commentEnd;
    } else if (character == '>') {
        error(ParseError::abruptClosingOfEmptyComment);
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInComment);
        emitCurrentToken();
        emitEndOfFile();
    } else {
        current.data += u'-';
        reconsumeIn(State::comment);
    }
}

// 13.2.5.45 https://html.spec.whatwg.org/multipage/parsing.html#comment-state
void Tokenizer::commentState(char32_t character) {
    if (character == '<') {
        appendTo(current.data, character);
        state = State::commentLessThanSign;
    } else if (character == '-') {
        state = State::commentEndDash;
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
        appendTo(current.data, replacementCharacter);
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInComment);
        emitCurrentToken();
        emitEndOfFile();
    } else {
        appendTo(current.data, character);
    }
}

// 13.2.5.46 https://html.spec.whatwg.org/multipage/parsing.html#comment-less-than-sign-state
void Tokenizer::commentLessThanSignState(char32_t character) {
    if (character == '!') {
        appendTo(current.data, character);
        state = State::commentLessThanSignBang;
    } else if (character == '<') {
        appendTo(current.data, character);
    } else {
        reconsumeIn(State::comment);
    }
}

// 13.2.5.47 https://html.spec.whatwg.org/multipage/parsing.html#comment-less-than-sign-bang-state
void Tokenizer::commentLessThanSignBangState(char32_t character) {
    if (character == '-') {
        state = State::commentLessThanSignBangDash;
    } else {
        reconsumeIn(State::comment);
    }
}

// 13.2.5.48 https://html.spec.whatwg.org/multipage/parsing.html#comment-less-than-sign-bang-dash-state
void Tokenizer::commentLessThanSignBangDashState(char32_t character) {
    if (character == '-') {
        state = State::commentLessThanSignBangDashDash;
    } else {
        reconsumeIn(State::commentEndDash);
    }
}

// 13.2.5.49 https://html.spec.whatwg.org/multipage/parsing.html#comment-less-than-sign-bang-dash-dash-state
void Tokenizer::commentLessThanSignBangDashDashState(char32_t character) {
    if (character != '>' && character != endOfFileCharacter) {
        error(ParseError::nestedComment);
    }
    reconsumeIn(State::commentEnd);
}

// 13.2.5.50 https://html.spec.whatwg.org/multipage/parsing.html#comment-end-dash-state
void Tokenizer::commentEndDashState(char32_t character) {
    if (character == '-') {
        state = State::commentEnd;
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInComment);
        emitCurrentToken();
        emitEndOfFile();
    } else {
        current.data += u'-';
        reconsumeIn(State::comment);
    }
}

// 13.2.5.51 https://html.spec.whatwg.org/multipage/parsing.html#comment-end-state
void Tokenizer::commentEndState(char32_t character) {
    if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == '!') {
        state = State::commentEndBang;
    } else if (character == '-') {
        current.data += u'-';
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInComment);
        emitCurrentToken();
        emitEndOfFile();
    } else {
        current.data += u"--";
        reconsumeIn(State::comment);
    }
}

// 13.2.5.52 https://html.spec.whatwg.org/multipage/parsing.html#comment-end-bang-state
void Tokenizer::commentEndBangState(char32_t character) {
    if (character == '-') {
        current.data += u"--!";
        state = State::commentEndDash;
    } else if (character == '>') {
        error(ParseError::incorrectlyClosedComment);
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInComment);
        emitCurrentToken();
        emitEndOfFile();
    } else {
        current.data += u"--!";
        reconsumeIn(State::comment);
    }
}

// 13.2.5.53 https://html.spec.whatwg.org/multipage/parsing.html#doctype-state
void Tokenizer::doctypeState(char32_t character) {
    if (isWhitespace(character)) {
        state = State::beforeDoctypeName;
    } else if (character == '>') {
        reconsumeIn(State::beforeDoctypeName);
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInDoctype);
        startDoctype();
        current.doctype.forceQuirks = true;
        emitCurrentToken();
        emitEndOfFile();
    } else {
        error(ParseError::missingWhitespaceBeforeDoctypeName);
        reconsumeIn(State::beforeDoctypeName);
    }
}

// 13.2.5.54 https://html.spec.whatwg.org/multipage/parsing.html#before-doctype-name-state
void Tokenizer::beforeDoctypeNameState(char32_t character) {
    if (isWhitespace(character)) {
        return;
    }
    if (character == '>') {
        error(ParseError::missingDoctypeName);
        startDoctype();
        current.doctype.forceQuirks = true;
        state = State::data;
        emitCurrentToken();
        return;
    }
    if (character == endOfFileCharacter) {
        error(ParseError::eofInDoctype);
        startDoctype();
        current.doctype.forceQuirks = true;
        emitCurrentToken();
        emitEndOfFile();
        return;
    }
    startDoctype();
    current.doctype.name.emplace();
    if (base::isAsciiUpperAlpha(character)) {
        appendTo(*current.doctype.name, base::asciiLower(character));
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
        appendTo(*current.doctype.name, replacementCharacter);
    } else {
        appendTo(*current.doctype.name, character);
    }
    state = State::doctypeName;
}

// 13.2.5.55 https://html.spec.whatwg.org/multipage/parsing.html#doctype-name-state
void Tokenizer::doctypeNameState(char32_t character) {
    if (isWhitespace(character)) {
        state = State::afterDoctypeName;
    } else if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (base::isAsciiUpperAlpha(character)) {
        appendTo(*current.doctype.name, base::asciiLower(character));
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
        appendTo(*current.doctype.name, replacementCharacter);
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInDoctype);
        current.doctype.forceQuirks = true;
        emitCurrentToken();
        emitEndOfFile();
    } else {
        appendTo(*current.doctype.name, character);
    }
}

// 13.2.5.56 https://html.spec.whatwg.org/multipage/parsing.html#after-doctype-name-state
void Tokenizer::afterDoctypeNameState(char32_t character) {
    if (isWhitespace(character)) {
        return;
    }
    if (character == '>') {
        state = State::data;
        emitCurrentToken();
        return;
    }
    if (character == endOfFileCharacter) {
        error(ParseError::eofInDoctype);
        current.doctype.forceQuirks = true;
        emitCurrentToken();
        emitEndOfFile();
        return;
    }
    // "The six characters starting from the current input character": this one and the next five.
    const char32_t lowered = base::asciiLower(character);
    const Lookahead publicRest = lowered == 'p' ? input.lookahead(u"UBLIC", true) : Lookahead::mismatch;
    const Lookahead systemRest = lowered == 's' ? input.lookahead(u"YSTEM", true) : Lookahead::mismatch;
    if (publicRest == Lookahead::needMore || systemRest == Lookahead::needMore) {
        waitForInput();
    } else if (publicRest == Lookahead::match) {
        input.skip(5);
        state = State::afterDoctypePublicKeyword;
    } else if (systemRest == Lookahead::match) {
        input.skip(5);
        state = State::afterDoctypeSystemKeyword;
    } else {
        error(ParseError::invalidCharacterSequenceAfterDoctypeName);
        current.doctype.forceQuirks = true;
        reconsumeIn(State::bogusDoctype);
    }
}

// 13.2.5.57 and 13.2.5.63 https://html.spec.whatwg.org/multipage/parsing.html#after-doctype-public-keyword-state,
// the same for the system keyword but for the identifier and errors.
void Tokenizer::afterDoctypeKeywordState(char32_t character, bool isPublic) {
    std::optional<std::u16string>& identifier =
        isPublic ? current.doctype.publicIdentifier : current.doctype.systemIdentifier;
    if (isWhitespace(character)) {
        state = isPublic ? State::beforeDoctypePublicIdentifier : State::beforeDoctypeSystemIdentifier;
    } else if (character == '"' || character == '\'') {
        error(isPublic ? ParseError::missingWhitespaceAfterDoctypePublicKeyword
                       : ParseError::missingWhitespaceAfterDoctypeSystemKeyword);
        identifier.emplace();
        if (isPublic) {
            state = character == '"' ? State::doctypePublicIdentifierDoubleQuoted
                                     : State::doctypePublicIdentifierSingleQuoted;
        } else {
            state = character == '"' ? State::doctypeSystemIdentifierDoubleQuoted
                                     : State::doctypeSystemIdentifierSingleQuoted;
        }
    } else if (character == '>') {
        error(isPublic ? ParseError::missingDoctypePublicIdentifier : ParseError::missingDoctypeSystemIdentifier);
        current.doctype.forceQuirks = true;
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInDoctype);
        current.doctype.forceQuirks = true;
        emitCurrentToken();
        emitEndOfFile();
    } else {
        error(isPublic ? ParseError::missingQuoteBeforeDoctypePublicIdentifier
                       : ParseError::missingQuoteBeforeDoctypeSystemIdentifier);
        current.doctype.forceQuirks = true;
        reconsumeIn(State::bogusDoctype);
    }
}

// 13.2.5.58 and 13.2.5.64 https://html.spec.whatwg.org/multipage/parsing.html#before-doctype-public-identifier-state,
// the same for the system identifier.
void Tokenizer::beforeDoctypeIdentifierState(char32_t character, bool isPublic) {
    std::optional<std::u16string>& identifier =
        isPublic ? current.doctype.publicIdentifier : current.doctype.systemIdentifier;
    if (isWhitespace(character)) {
        return;
    }
    if (character == '"' || character == '\'') {
        identifier.emplace();
        if (isPublic) {
            state = character == '"' ? State::doctypePublicIdentifierDoubleQuoted
                                     : State::doctypePublicIdentifierSingleQuoted;
        } else {
            state = character == '"' ? State::doctypeSystemIdentifierDoubleQuoted
                                     : State::doctypeSystemIdentifierSingleQuoted;
        }
    } else if (character == '>') {
        error(isPublic ? ParseError::missingDoctypePublicIdentifier : ParseError::missingDoctypeSystemIdentifier);
        current.doctype.forceQuirks = true;
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInDoctype);
        current.doctype.forceQuirks = true;
        emitCurrentToken();
        emitEndOfFile();
    } else {
        error(isPublic ? ParseError::missingQuoteBeforeDoctypePublicIdentifier
                       : ParseError::missingQuoteBeforeDoctypeSystemIdentifier);
        current.doctype.forceQuirks = true;
        reconsumeIn(State::bogusDoctype);
    }
}

// 13.2.5.59, 13.2.5.60, 13.2.5.65 and 13.2.5.66
// https://html.spec.whatwg.org/multipage/parsing.html#doctype-public-identifier-(double-quoted)-state: the four
// differ only in the quote and the identifier.
void Tokenizer::doctypeIdentifierQuotedState(char32_t character, char32_t quote, bool isPublic) {
    std::u16string& identifier = isPublic ? *current.doctype.publicIdentifier : *current.doctype.systemIdentifier;
    if (character == quote) {
        state = isPublic ? State::afterDoctypePublicIdentifier : State::afterDoctypeSystemIdentifier;
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
        appendTo(identifier, replacementCharacter);
    } else if (character == '>') {
        error(isPublic ? ParseError::abruptDoctypePublicIdentifier : ParseError::abruptDoctypeSystemIdentifier);
        current.doctype.forceQuirks = true;
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInDoctype);
        current.doctype.forceQuirks = true;
        emitCurrentToken();
        emitEndOfFile();
    } else {
        appendTo(identifier, character);
    }
}

// 13.2.5.61 https://html.spec.whatwg.org/multipage/parsing.html#after-doctype-public-identifier-state
void Tokenizer::afterDoctypePublicIdentifierState(char32_t character) {
    if (isWhitespace(character)) {
        state = State::betweenDoctypePublicAndSystemIdentifiers;
    } else if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == '"' || character == '\'') {
        error(ParseError::missingWhitespaceBetweenDoctypePublicAndSystemIdentifiers);
        current.doctype.systemIdentifier.emplace();
        state =
            character == '"' ? State::doctypeSystemIdentifierDoubleQuoted : State::doctypeSystemIdentifierSingleQuoted;
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInDoctype);
        current.doctype.forceQuirks = true;
        emitCurrentToken();
        emitEndOfFile();
    } else {
        error(ParseError::missingQuoteBeforeDoctypeSystemIdentifier);
        current.doctype.forceQuirks = true;
        reconsumeIn(State::bogusDoctype);
    }
}

// 13.2.5.62 https://html.spec.whatwg.org/multipage/parsing.html#between-doctype-public-and-system-identifiers-state
void Tokenizer::betweenDoctypePublicAndSystemIdentifiersState(char32_t character) {
    if (isWhitespace(character)) {
        return;
    }
    if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == '"' || character == '\'') {
        current.doctype.systemIdentifier.emplace();
        state =
            character == '"' ? State::doctypeSystemIdentifierDoubleQuoted : State::doctypeSystemIdentifierSingleQuoted;
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInDoctype);
        current.doctype.forceQuirks = true;
        emitCurrentToken();
        emitEndOfFile();
    } else {
        error(ParseError::missingQuoteBeforeDoctypeSystemIdentifier);
        current.doctype.forceQuirks = true;
        reconsumeIn(State::bogusDoctype);
    }
}

// 13.2.5.67 https://html.spec.whatwg.org/multipage/parsing.html#after-doctype-system-identifier-state
void Tokenizer::afterDoctypeSystemIdentifierState(char32_t character) {
    if (isWhitespace(character)) {
        return;
    }
    if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInDoctype);
        current.doctype.forceQuirks = true;
        emitCurrentToken();
        emitEndOfFile();
    } else {
        // Unlike the states before it, this error leaves force-quirks off.
        error(ParseError::unexpectedCharacterAfterDoctypeSystemIdentifier);
        reconsumeIn(State::bogusDoctype);
    }
}

// 13.2.5.68 https://html.spec.whatwg.org/multipage/parsing.html#bogus-doctype-state
void Tokenizer::bogusDoctypeState(char32_t character) {
    if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
    } else if (character == endOfFileCharacter) {
        emitCurrentToken();
        emitEndOfFile();
    }
}

// 13.2.5.72 https://html.spec.whatwg.org/multipage/parsing.html#processing-instruction-open-state
void Tokenizer::processingInstructionOpenState(char32_t character) {
    if (base::isAsciiAlpha(character) || character == '_') {
        reconsumeIn(State::processingInstructionTarget);
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInProcessingInstruction);
        emitEndOfFile();
    } else {
        error(ParseError::invalidFirstCharacterOfProcessingInstructionTarget);
        convertTemporaryBufferToComment();
        reconsumeIn(State::bogusComment);
    }
}

// 13.2.5.73 https://html.spec.whatwg.org/multipage/parsing.html#processing-instruction-target-state
void Tokenizer::processingInstructionTargetState(char32_t character) {
    if (isWhitespace(character) || character == '?' || character == '>') {
        if (equalsIgnoringAsciiCase(temporaryBuffer, u"xml") ||
            equalsIgnoringAsciiCase(temporaryBuffer, u"xml-stylesheet")) {
            error(ParseError::disallowedProcessingInstructionTarget);
            convertTemporaryBufferToComment();
            reconsumeIn(State::bogusComment);
            return;
        }
        current.reset(TokenType::processingInstruction);
        current.name = temporaryBuffer;
        processingInstructionStart = currentOffset;
        reconsumeIn(State::afterProcessingInstructionTarget);
    } else if (base::isAsciiAlphanumeric(character) || character == '-' || character == '_') {
        appendTo(temporaryBuffer, character);
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInProcessingInstruction);
        emitEndOfFile();
    } else {
        error(ParseError::invalidProcessingInstructionTarget);
        convertTemporaryBufferToComment();
        reconsumeIn(State::bogusComment);
    }
}

// 13.2.5.74 https://html.spec.whatwg.org/multipage/parsing.html#after-processing-instruction-target-state
void Tokenizer::afterProcessingInstructionTargetState(char32_t character) {
    if (!isWhitespace(character)) {
        reconsumeIn(State::processingInstructionData);
    }
}

// 13.2.5.75 https://html.spec.whatwg.org/multipage/parsing.html#processing-instruction-data-state. Its end-of-file
// error and the questionable state's are placed where the token was created, as html5lib's tests place them.
void Tokenizer::processingInstructionDataState(char32_t character) {
    if (character == '?') {
        state = State::processingInstructionQuestionable;
    } else if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        errorAt(ParseError::eofInProcessingInstruction, processingInstructionStart);
        emitEndOfFile();
    } else {
        appendTo(current.data, character);
    }
}

// 13.2.5.76 https://html.spec.whatwg.org/multipage/parsing.html#processing-instruction-questionable-state
void Tokenizer::processingInstructionQuestionableState(char32_t character) {
    if (character == '>') {
        state = State::data;
        emitCurrentToken();
    } else if (character == endOfFileCharacter) {
        errorAt(ParseError::eofInProcessingInstruction, processingInstructionStart);
        emitEndOfFile();
    } else {
        current.data += u'?';
        reconsumeIn(State::processingInstructionData);
    }
}

} // namespace html
