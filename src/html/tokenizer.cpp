#include "html/tokenizer.h"

#include "base/ascii.h"
#include "base/utf16.h"
#include "encoding/single_byte_indexes.h"

#include <algorithm>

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

// https://infra.spec.whatwg.org/#control: a C0 control, or U+007F to U+009F.
bool isControl(char32_t codePoint) {
    return codePoint <= 0x1F || (codePoint >= 0x7F && codePoint <= 0x9F);
}

// Controls less ASCII whitespace and NUL, as the input stream's errors name them.
bool isReportedControl(char32_t codePoint) {
    return isControl(codePoint) && codePoint != 0 && !isWhitespace(codePoint);
}

bool isAsciiHexDigit(char32_t character) {
    return base::isAsciiDigit(character) || (character >= 'A' && character <= 'F') ||
           (character >= 'a' && character <= 'f');
}

// The value of an ASCII hex digit: the spec's subtracting 0x30, 0x37 or 0x57.
std::uint32_t hexDigitValue(char32_t digit) {
    if (base::isAsciiDigit(digit)) {
        return digit - 0x30;
    }
    return base::isAsciiUpperAlpha(digit) ? digit - 0x37 : digit - 0x57;
}

// A numeric reference's code grows without bound in the spec; past U+10FFFF every value ends the same (U+FFFD), so it
// stops growing there and never overflows, however many digits a page writes.
std::uint32_t grownCode(std::uint32_t code, std::uint32_t base, std::uint32_t digit) {
    return std::min<std::uint32_t>(code * base + digit, 0x110000);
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
        // Every token before the current character has been handed out: nothing reads that text again, unless a
        // character reference's name is still being read, which may go back to its start.
        input.dropText(readingName ? std::min(currentOffset, nameStart) : currentOffset);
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
        if (state == State::numericCharacterReferenceEnd) {
            numericCharacterReferenceEndState();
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
    case State::rcdata:
        return rcdataState(character);
    case State::rawtext:
        return rawTextState(character, State::rawtextLessThanSign);
    case State::scriptData:
        return rawTextState(character, State::scriptDataLessThanSign);
    case State::plaintext:
        return plaintextState(character);
    case State::tagOpen:
        return tagOpenState(character);
    case State::endTagOpen:
        return endTagOpenState(character);
    case State::tagName:
        return tagNameState(character);
    case State::rcdataLessThanSign:
        return textLessThanSignState(character, State::rcdataEndTagOpen, State::rcdata);
    case State::rcdataEndTagOpen:
        return textEndTagOpenState(character, State::rcdataEndTagName, State::rcdata);
    case State::rcdataEndTagName:
        return textEndTagNameState(character, State::rcdata);
    case State::rawtextLessThanSign:
        return textLessThanSignState(character, State::rawtextEndTagOpen, State::rawtext);
    case State::rawtextEndTagOpen:
        return textEndTagOpenState(character, State::rawtextEndTagName, State::rawtext);
    case State::rawtextEndTagName:
        return textEndTagNameState(character, State::rawtext);
    case State::scriptDataLessThanSign:
        return scriptDataLessThanSignState(character);
    case State::scriptDataEndTagOpen:
        return textEndTagOpenState(character, State::scriptDataEndTagName, State::scriptData);
    case State::scriptDataEndTagName:
        return textEndTagNameState(character, State::scriptData);
    case State::scriptDataEscapeStart:
        return scriptDataEscapeStartState(character, State::scriptDataEscapeStartDash);
    case State::scriptDataEscapeStartDash:
        return scriptDataEscapeStartState(character, State::scriptDataEscapedDashDash);
    case State::scriptDataEscaped:
        return scriptDataEscapedState(character, false);
    case State::scriptDataEscapedDash:
        return scriptDataEscapedDashState(character, false, false);
    case State::scriptDataEscapedDashDash:
        return scriptDataEscapedDashState(character, false, true);
    case State::scriptDataEscapedLessThanSign:
        return scriptDataEscapedLessThanSignState(character);
    case State::scriptDataEscapedEndTagOpen:
        return textEndTagOpenState(character, State::scriptDataEscapedEndTagName, State::scriptDataEscaped);
    case State::scriptDataEscapedEndTagName:
        return textEndTagNameState(character, State::scriptDataEscaped);
    case State::scriptDataDoubleEscapeStart:
        return scriptDataDoubleEscapeBoundaryState(character, State::scriptDataDoubleEscaped, State::scriptDataEscaped);
    case State::scriptDataDoubleEscaped:
        return scriptDataEscapedState(character, true);
    case State::scriptDataDoubleEscapedDash:
        return scriptDataEscapedDashState(character, true, false);
    case State::scriptDataDoubleEscapedDashDash:
        return scriptDataEscapedDashState(character, true, true);
    case State::scriptDataDoubleEscapedLessThanSign:
        return scriptDataDoubleEscapedLessThanSignState(character);
    case State::scriptDataDoubleEscapeEnd:
        return scriptDataDoubleEscapeBoundaryState(character, State::scriptDataEscaped, State::scriptDataDoubleEscaped);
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
    case State::cdataSection:
        return cdataSectionState(character);
    case State::cdataSectionBracket:
        return cdataSectionBracketState(character);
    case State::cdataSectionEnd:
        return cdataSectionEndState(character);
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
    case State::characterReference:
        return characterReferenceState(character);
    case State::namedCharacterReference:
        return namedCharacterReferenceState(character);
    case State::ambiguousAmpersand:
        return ambiguousAmpersandState(character);
    case State::numericCharacterReference:
        return numericCharacterReferenceState(character);
    case State::hexadecimalCharacterReferenceStart:
        return hexadecimalCharacterReferenceStartState(character);
    case State::hexadecimalCharacterReference:
        return hexadecimalCharacterReferenceState(character);
    case State::decimalCharacterReference:
        return decimalCharacterReferenceState(character);
    case State::numericCharacterReferenceEnd:
        // run() handles it before consuming anything.
        return;
    }
}

void Tokenizer::error(ParseError parseError) {
    errorAt(parseError, currentOffset);
}

std::size_t Tokenizer::nextCharacterOffset() const {
    return reconsume ? currentOffset : input.offset();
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
// is an error when it is emitted; a start tag's name is kept for the appropriate end tag.
void Tokenizer::emitCurrentToken() {
    if (current.type == TokenType::startTag) {
        lastStartTagName = current.name;
    } else if (current.type == TokenType::endTag) {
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
    case '&':
        startCharacterReference(State::data);
        return;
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

// The end tag name states call it once the name has a letter, so the empty last name before any start tag matches
// none, as the spec's "no start tag has been emitted" says.
bool Tokenizer::isAppropriateEndTag() const {
    return current.name == lastStartTagName;
}

// 13.2.5.2 https://html.spec.whatwg.org/multipage/parsing.html#rcdata-state
void Tokenizer::rcdataState(char32_t character) {
    switch (character) {
    case '&':
        startCharacterReference(State::rcdata);
        return;
    case '<':
        state = State::rcdataLessThanSign;
        return;
    case 0:
        error(ParseError::unexpectedNullCharacter);
        emitCharacter(replacementCharacter);
        return;
    case endOfFileCharacter:
        emitEndOfFile();
        return;
    default:
        emitCharacter(character);
        return;
    }
}

// 13.2.5.3 https://html.spec.whatwg.org/multipage/parsing.html#rawtext-state and 13.2.5.4
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-state
void Tokenizer::rawTextState(char32_t character, State lessThanSign) {
    switch (character) {
    case '<':
        state = lessThanSign;
        return;
    case 0:
        error(ParseError::unexpectedNullCharacter);
        emitCharacter(replacementCharacter);
        return;
    case endOfFileCharacter:
        emitEndOfFile();
        return;
    default:
        emitCharacter(character);
        return;
    }
}

// 13.2.5.5 https://html.spec.whatwg.org/multipage/parsing.html#plaintext-state
void Tokenizer::plaintextState(char32_t character) {
    switch (character) {
    case 0:
        error(ParseError::unexpectedNullCharacter);
        emitCharacter(replacementCharacter);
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

// 13.2.5.9 https://html.spec.whatwg.org/multipage/parsing.html#rcdata-less-than-sign-state, 13.2.5.12
// https://html.spec.whatwg.org/multipage/parsing.html#rawtext-less-than-sign-state, and the "/" and anything else
// steps of script data's two (13.2.5.15 and 13.2.5.23)
void Tokenizer::textLessThanSignState(char32_t character, State endTagOpen, State text) {
    if (character == '/') {
        temporaryBuffer.clear();
        state = endTagOpen;
    } else {
        emitCharacter('<');
        reconsumeIn(text);
    }
}

// 13.2.5.10 https://html.spec.whatwg.org/multipage/parsing.html#rcdata-end-tag-open-state, 13.2.5.13
// https://html.spec.whatwg.org/multipage/parsing.html#rawtext-end-tag-open-state, 13.2.5.16
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-end-tag-open-state and 13.2.5.24
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-escaped-end-tag-open-state
void Tokenizer::textEndTagOpenState(char32_t character, State endTagName, State text) {
    if (base::isAsciiAlpha(character)) {
        startTag(TokenType::endTag);
        reconsumeIn(endTagName);
    } else {
        emitCharacter('<');
        emitCharacter('/');
        reconsumeIn(text);
    }
}

// 13.2.5.11 https://html.spec.whatwg.org/multipage/parsing.html#rcdata-end-tag-name-state, 13.2.5.14
// https://html.spec.whatwg.org/multipage/parsing.html#rawtext-end-tag-name-state, 13.2.5.17
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-end-tag-name-state and 13.2.5.25
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-escaped-end-tag-name-state
void Tokenizer::textEndTagNameState(char32_t character, State text) {
    if (isWhitespace(character) && isAppropriateEndTag()) {
        state = State::beforeAttributeName;
    } else if (character == '/' && isAppropriateEndTag()) {
        state = State::selfClosingStartTag;
    } else if (character == '>' && isAppropriateEndTag()) {
        state = State::data;
        emitCurrentToken();
    } else if (base::isAsciiAlpha(character)) {
        appendTo(current.name, base::asciiLower(character));
        appendTo(temporaryBuffer, character);
    } else {
        // Anything else, and the cases above when the end tag is not appropriate.
        emitCharacter('<');
        emitCharacter('/');
        for (const char16_t unit : temporaryBuffer) {
            emitCharacter(unit);
        }
        reconsumeIn(text);
    }
}

// 13.2.5.15 https://html.spec.whatwg.org/multipage/parsing.html#script-data-less-than-sign-state
void Tokenizer::scriptDataLessThanSignState(char32_t character) {
    if (character == '!') {
        state = State::scriptDataEscapeStart;
        emitCharacter('<');
        emitCharacter('!');
        return;
    }
    textLessThanSignState(character, State::scriptDataEndTagOpen, State::scriptData);
}

// 13.2.5.18 https://html.spec.whatwg.org/multipage/parsing.html#script-data-escape-start-state and 13.2.5.19
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-escape-start-dash-state
void Tokenizer::scriptDataEscapeStartState(char32_t character, State onDash) {
    if (character == '-') {
        state = onDash;
        emitCharacter('-');
    } else {
        reconsumeIn(State::scriptData);
    }
}

// 13.2.5.20 https://html.spec.whatwg.org/multipage/parsing.html#script-data-escaped-state and 13.2.5.27
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-double-escaped-state
void Tokenizer::scriptDataEscapedState(char32_t character, bool doubleEscaped) {
    switch (character) {
    case '-':
        state = doubleEscaped ? State::scriptDataDoubleEscapedDash : State::scriptDataEscapedDash;
        emitCharacter('-');
        return;
    case '<':
        // Double-escaped text emits the sign now; escaped text decides in its less-than sign state.
        if (doubleEscaped) {
            state = State::scriptDataDoubleEscapedLessThanSign;
            emitCharacter('<');
        } else {
            state = State::scriptDataEscapedLessThanSign;
        }
        return;
    case 0:
        error(ParseError::unexpectedNullCharacter);
        emitCharacter(replacementCharacter);
        return;
    case endOfFileCharacter:
        error(ParseError::eofInScriptHtmlCommentLikeText);
        emitEndOfFile();
        return;
    default:
        emitCharacter(character);
        return;
    }
}

// 13.2.5.21 https://html.spec.whatwg.org/multipage/parsing.html#script-data-escaped-dash-state, 13.2.5.22
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-escaped-dash-dash-state, 13.2.5.28
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-double-escaped-dash-state and 13.2.5.29
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-double-escaped-dash-dash-state
void Tokenizer::scriptDataEscapedDashState(char32_t character, bool doubleEscaped, bool afterTwoDashes) {
    const State text = doubleEscaped ? State::scriptDataDoubleEscaped : State::scriptDataEscaped;
    if (character == '-') {
        // Dash moves on to dash dash; dash dash stays.
        if (!afterTwoDashes) {
            state = doubleEscaped ? State::scriptDataDoubleEscapedDashDash : State::scriptDataEscapedDashDash;
        }
        emitCharacter('-');
    } else if (character == '<') {
        // The same steps as the escaped and double-escaped states'.
        scriptDataEscapedState(character, doubleEscaped);
    } else if (character == '>' && afterTwoDashes) {
        state = State::scriptData;
        emitCharacter('>');
    } else if (character == 0) {
        error(ParseError::unexpectedNullCharacter);
        state = text;
        emitCharacter(replacementCharacter);
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInScriptHtmlCommentLikeText);
        emitEndOfFile();
    } else {
        state = text;
        emitCharacter(character);
    }
}

// 13.2.5.23 https://html.spec.whatwg.org/multipage/parsing.html#script-data-escaped-less-than-sign-state
void Tokenizer::scriptDataEscapedLessThanSignState(char32_t character) {
    if (base::isAsciiAlpha(character)) {
        temporaryBuffer.clear();
        emitCharacter('<');
        reconsumeIn(State::scriptDataDoubleEscapeStart);
        return;
    }
    textLessThanSignState(character, State::scriptDataEscapedEndTagOpen, State::scriptDataEscaped);
}

// 13.2.5.26 https://html.spec.whatwg.org/multipage/parsing.html#script-data-double-escape-start-state and 13.2.5.31
// https://html.spec.whatwg.org/multipage/parsing.html#script-data-double-escape-end-state
void Tokenizer::scriptDataDoubleEscapeBoundaryState(char32_t character, State ifScript, State otherwise) {
    if (isWhitespace(character) || character == '/' || character == '>') {
        state = temporaryBuffer == u"script" ? ifScript : otherwise;
        emitCharacter(character);
    } else if (base::isAsciiAlpha(character)) {
        appendTo(temporaryBuffer, base::asciiLower(character));
        emitCharacter(character);
    } else {
        reconsumeIn(otherwise);
    }
}

// 13.2.5.30 https://html.spec.whatwg.org/multipage/parsing.html#script-data-double-escaped-less-than-sign-state
void Tokenizer::scriptDataDoubleEscapedLessThanSignState(char32_t character) {
    if (character == '/') {
        temporaryBuffer.clear();
        state = State::scriptDataDoubleEscapeEnd;
        emitCharacter('/');
    } else {
        reconsumeIn(State::scriptDataDoubleEscaped);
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
// the same but for the quote.
void Tokenizer::attributeValueQuotedState(char32_t character, char32_t quote) {
    if (character == quote) {
        state = State::afterAttributeValueQuoted;
    } else if (character == '&') {
        startCharacterReference(quote == '"' ? State::attributeValueDoubleQuoted : State::attributeValueSingleQuoted);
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

// 13.2.5.38 https://html.spec.whatwg.org/multipage/parsing.html#attribute-value-(unquoted)-state
void Tokenizer::attributeValueUnquotedState(char32_t character) {
    if (isWhitespace(character)) {
        state = State::beforeAttributeName;
    } else if (character == '&') {
        startCharacterReference(State::attributeValueUnquoted);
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
        input.skip(7);
        if (cdataAllowed) {
            state = State::cdataSection;
        } else {
            errorAt(ParseError::cdataInHtmlContent, input.offset() - 1);
            startComment(u"[CDATA[");
            state = State::bogusComment;
        }
    } else if (comment == Lookahead::needMore || doctypeWord == Lookahead::needMore || cdata == Lookahead::needMore) {
        return false;
    } else {
        errorAt(ParseError::incorrectlyOpenedComment, nextCharacterOffset());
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

// 13.2.5.69 https://html.spec.whatwg.org/multipage/parsing.html#cdata-section-state. A NULL is emitted as it is: the
// tree builder's rules for foreign content, the only place CDATA sections open, handle it.
void Tokenizer::cdataSectionState(char32_t character) {
    if (character == ']') {
        state = State::cdataSectionBracket;
    } else if (character == endOfFileCharacter) {
        error(ParseError::eofInCdata);
        emitEndOfFile();
    } else {
        emitCharacter(character);
    }
}

// 13.2.5.70 https://html.spec.whatwg.org/multipage/parsing.html#cdata-section-bracket-state
void Tokenizer::cdataSectionBracketState(char32_t character) {
    if (character == ']') {
        state = State::cdataSectionEnd;
    } else {
        emitCharacter(']');
        reconsumeIn(State::cdataSection);
    }
}

// 13.2.5.71 https://html.spec.whatwg.org/multipage/parsing.html#cdata-section-end-state
void Tokenizer::cdataSectionEndState(char32_t character) {
    if (character == ']') {
        emitCharacter(']');
    } else if (character == '>') {
        state = State::data;
    } else {
        emitCharacter(']');
        emitCharacter(']');
        reconsumeIn(State::cdataSection);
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

// https://html.spec.whatwg.org/multipage/parsing.html#charref-in-attribute
bool Tokenizer::consumedAsPartOfAttribute() const {
    return returnState == State::attributeValueDoubleQuoted || returnState == State::attributeValueSingleQuoted ||
           returnState == State::attributeValueUnquoted;
}

// https://html.spec.whatwg.org/multipage/parsing.html#flush-code-points-consumed-as-a-character-reference
void Tokenizer::flushCodePointsConsumedAsACharacterReference() {
    if (consumedAsPartOfAttribute()) {
        currentAttribute->value += temporaryBuffer;
    } else {
        characters.data += temporaryBuffer;
    }
}

// What each state with a U+0026 AMPERSAND (&) entry does: "Set the return state to ... Switch to the character
// reference state."
void Tokenizer::startCharacterReference(State returnTo) {
    returnState = returnTo;
    state = State::characterReference;
}

// 13.2.5.77 https://html.spec.whatwg.org/multipage/parsing.html#character-reference-state
void Tokenizer::characterReferenceState(char32_t character) {
    temporaryBuffer = u"&";
    if (base::isAsciiAlphanumeric(character)) {
        matcher.reset();
        nameStart = currentOffset;
        readingName = true;
        reconsumeIn(State::namedCharacterReference);
    } else if (character == '#') {
        appendTo(temporaryBuffer, character);
        characterReferenceCode = 0;
        state = State::numericCharacterReference;
    } else {
        flushCodePointsConsumedAsACharacterReference();
        reconsumeIn(returnState);
    }
}

// 13.2.5.78 https://html.spec.whatwg.org/multipage/parsing.html#named-character-reference-state: "consume the maximum
// number of characters possible" one character at a time, while some name continues with them; then
// finishNamedCharacterReference() goes back to just after the longest name.
void Tokenizer::namedCharacterReferenceState(char32_t character) {
    if (character != endOfFileCharacter && matcher.advance(character)) {
        appendTo(temporaryBuffer, character);
        return;
    }
    finishNamedCharacterReference();
}

// The named character reference state once no name continues: what was read past the longest name was never
// consumed, so the input goes back to just after it (to the name's start when none matched).
void Tokenizer::finishNamedCharacterReference() {
    readingName = false;
    const NamedCharacterReference* match = matcher.match();
    if (match == nullptr) {
        input.rewindTo(nameStart);
        temporaryBuffer = u"&";
        flushCodePointsConsumedAsACharacterReference();
        state = State::ambiguousAmpersand;
        return;
    }
    const std::string_view name = nameOf(*match);
    input.rewindTo(nameStart + name.size());
    temporaryBuffer.resize(1 + name.size());
    const bool endsWithSemicolon = name.back() == ';';
    if (consumedAsPartOfAttribute() && !endsWithSemicolon) {
        const char32_t next = input.hasNext() ? input.peek() : endOfFileCharacter;
        if (next == '=' || base::isAsciiAlphanumeric(next)) {
            flushCodePointsConsumedAsACharacterReference();
            state = returnState;
            return;
        }
    }
    if (!endsWithSemicolon) {
        errorAt(ParseError::missingSemicolonAfterCharacterReference, nextCharacterOffset());
    }
    temporaryBuffer.clear();
    temporaryBuffer += match->value[0];
    if (match->value[1] != 0) {
        temporaryBuffer += match->value[1];
    }
    flushCodePointsConsumedAsACharacterReference();
    state = returnState;
}

// 13.2.5.79 https://html.spec.whatwg.org/multipage/parsing.html#ambiguous-ampersand-state
void Tokenizer::ambiguousAmpersandState(char32_t character) {
    if (base::isAsciiAlphanumeric(character)) {
        if (consumedAsPartOfAttribute()) {
            appendToAttributeValue(character);
        } else {
            emitCharacter(character);
        }
    } else if (character == ';') {
        error(ParseError::unknownNamedCharacterReference);
        reconsumeIn(returnState);
    } else {
        reconsumeIn(returnState);
    }
}

// 13.2.5.80 https://html.spec.whatwg.org/multipage/parsing.html#numeric-character-reference-state. Its "set the
// character reference code to zero" is done on the way in, by the character reference state.
void Tokenizer::numericCharacterReferenceState(char32_t character) {
    if (character == 'x' || character == 'X') {
        appendTo(temporaryBuffer, character);
        state = State::hexadecimalCharacterReferenceStart;
    } else if (base::isAsciiDigit(character)) {
        reconsumeIn(State::decimalCharacterReference);
    } else {
        error(ParseError::absenceOfDigitsInNumericCharacterReference);
        flushCodePointsConsumedAsACharacterReference();
        reconsumeIn(returnState);
    }
}

// 13.2.5.81 https://html.spec.whatwg.org/multipage/parsing.html#hexadecimal-character-reference-start-state
void Tokenizer::hexadecimalCharacterReferenceStartState(char32_t character) {
    if (isAsciiHexDigit(character)) {
        reconsumeIn(State::hexadecimalCharacterReference);
    } else {
        error(ParseError::absenceOfDigitsInNumericCharacterReference);
        flushCodePointsConsumedAsACharacterReference();
        reconsumeIn(returnState);
    }
}

// 13.2.5.82 https://html.spec.whatwg.org/multipage/parsing.html#hexadecimal-character-reference-state
void Tokenizer::hexadecimalCharacterReferenceState(char32_t character) {
    if (isAsciiHexDigit(character)) {
        characterReferenceCode = grownCode(characterReferenceCode, 16, hexDigitValue(character));
    } else if (character == ';') {
        state = State::numericCharacterReferenceEnd;
    } else {
        reconsumeIn(State::numericCharacterReferenceEnd);
        errorAt(ParseError::missingSemicolonAfterCharacterReference, nextCharacterOffset());
    }
}

// 13.2.5.83 https://html.spec.whatwg.org/multipage/parsing.html#decimal-character-reference-state
void Tokenizer::decimalCharacterReferenceState(char32_t character) {
    if (base::isAsciiDigit(character)) {
        characterReferenceCode = grownCode(characterReferenceCode, 10, character - 0x30);
    } else if (character == ';') {
        state = State::numericCharacterReferenceEnd;
    } else {
        reconsumeIn(State::numericCharacterReferenceEnd);
        errorAt(ParseError::missingSemicolonAfterCharacterReference, nextCharacterOffset());
    }
}

// 13.2.5.84 https://html.spec.whatwg.org/multipage/parsing.html#numeric-character-reference-end-state. Consumes
// nothing: a character the state before said to reconsume stays to be reconsumed in the return state. Its errors, and
// both missing-semicolon-after-character-reference errors, are placed at the next input character, as html5lib's
// tests place them. The table of
// 0x80 to 0x9F is windows-1252's bytes there, read from the Encoding spec's index rather than copied: the five
// numbers the table leaves out are themselves in that index, as the spec leaves them.
void Tokenizer::numericCharacterReferenceEndState() {
    char32_t code = characterReferenceCode;
    if (code == 0) {
        errorAt(ParseError::nullCharacterReference, nextCharacterOffset());
        code = replacementCharacter;
    }
    if (code > 0x10FFFF) {
        errorAt(ParseError::characterReferenceOutsideUnicodeRange, nextCharacterOffset());
        code = replacementCharacter;
    }
    if (base::isSurrogate(code)) {
        errorAt(ParseError::surrogateCharacterReference, nextCharacterOffset());
        code = replacementCharacter;
    }
    if (isNoncharacter(code)) {
        errorAt(ParseError::noncharacterCharacterReference, nextCharacterOffset());
    }
    if (code == 0x0D || (isControl(code) && !isWhitespace(code))) {
        errorAt(ParseError::controlCharacterReference, nextCharacterOffset());
        if (code >= 0x80 && code <= 0x9F) {
            code = (*encoding::singleByteIndex(encoding::Encoding::windows1252))[code - 0x80];
        }
    }
    temporaryBuffer.clear();
    appendTo(temporaryBuffer, code);
    flushCodePointsConsumedAsACharacterReference();
    state = returnState;
}

} // namespace html
