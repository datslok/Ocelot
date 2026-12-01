#pragma once

#include "html/input_stream.h"
#include "html/named_character_reference_matcher.h"
#include "html/parse_error.h"
#include "html/token.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace html {

// The tokenizer's states (https://html.spec.whatwg.org/multipage/parsing.html#tokenization), by the spec's names, in
// its order.
enum class State {
    data,
    rcdata,
    rawtext,
    scriptData,
    plaintext,
    tagOpen,
    endTagOpen,
    tagName,
    rcdataLessThanSign,
    rcdataEndTagOpen,
    rcdataEndTagName,
    rawtextLessThanSign,
    rawtextEndTagOpen,
    rawtextEndTagName,
    scriptDataLessThanSign,
    scriptDataEndTagOpen,
    scriptDataEndTagName,
    scriptDataEscapeStart,
    scriptDataEscapeStartDash,
    scriptDataEscaped,
    scriptDataEscapedDash,
    scriptDataEscapedDashDash,
    scriptDataEscapedLessThanSign,
    scriptDataEscapedEndTagOpen,
    scriptDataEscapedEndTagName,
    scriptDataDoubleEscapeStart,
    scriptDataDoubleEscaped,
    scriptDataDoubleEscapedDash,
    scriptDataDoubleEscapedDashDash,
    scriptDataDoubleEscapedLessThanSign,
    scriptDataDoubleEscapeEnd,
    beforeAttributeName,
    attributeName,
    afterAttributeName,
    beforeAttributeValue,
    attributeValueDoubleQuoted,
    attributeValueSingleQuoted,
    attributeValueUnquoted,
    afterAttributeValueQuoted,
    selfClosingStartTag,
    bogusComment,
    markupDeclarationOpen,
    commentStart,
    commentStartDash,
    comment,
    commentLessThanSign,
    commentLessThanSignBang,
    commentLessThanSignBangDash,
    commentLessThanSignBangDashDash,
    commentEndDash,
    commentEnd,
    commentEndBang,
    doctype,
    beforeDoctypeName,
    doctypeName,
    afterDoctypeName,
    afterDoctypePublicKeyword,
    beforeDoctypePublicIdentifier,
    doctypePublicIdentifierDoubleQuoted,
    doctypePublicIdentifierSingleQuoted,
    afterDoctypePublicIdentifier,
    betweenDoctypePublicAndSystemIdentifiers,
    afterDoctypeSystemKeyword,
    beforeDoctypeSystemIdentifier,
    doctypeSystemIdentifierDoubleQuoted,
    doctypeSystemIdentifierSingleQuoted,
    afterDoctypeSystemIdentifier,
    bogusDoctype,
    cdataSection,
    cdataSectionBracket,
    cdataSectionEnd,
    processingInstructionOpen,
    processingInstructionTarget,
    afterProcessingInstructionTarget,
    processingInstructionData,
    processingInstructionQuestionable,
    characterReference,
    namedCharacterReference,
    ambiguousAmpersand,
    numericCharacterReference,
    hexadecimalCharacterReferenceStart,
    hexadecimalCharacterReference,
    decimalCharacterReference,
    numericCharacterReferenceEnd,
};

// The spec's state machine, fed text in chunks and asked for one token at a time: the tree builder pulls a token,
// handles it, may switch the state, then pulls the next. Every bit of state lives here, never on the C++ stack, so it
// stops wherever the input runs out and goes on when more arrives. Cost: each character is consumed once (plus the
// few a lookahead reads twice); memory is the text not yet consumed and the tokens' strings, reused.
class Tokenizer {
public:
    using ErrorReporter = std::function<void(ParseError, SourcePosition)>;

    void appendInput(std::u16string_view text) {
        input.append(text);
    }

    // The end of the input: the next tokens run to the end-of-file token.
    void closeInput() {
        input.close();
    }

    // The next token, valid until the next call; nullptr when the input runs out before one is complete (append more
    // or close it). After the end-of-file token, the end-of-file token again. A run of characters may come in pieces
    // when the input arrives in pieces.
    const Token* nextToken();

    // The tree builder's switch (and the tests' initial state).
    void switchTo(State newState) {
        state = newState;
    }

    // The last start tag's name, as if this tokenizer had emitted it: for html5lib's tokenizer tests, whose
    // lastStartTag ends RCDATA, RAWTEXT or script data. Fragment parsing leaves it empty: "there is no appropriate end
    // tag token in the fragment case".
    void setLastStartTagName(std::u16string_view name) {
        lastStartTagName = name;
    }

    // The tree builder's answer to the markup declaration open state's question: whether there is an adjusted current
    // node outside the HTML namespace (foreign content, SVG or MathML), where <![CDATA[ opens a CDATA section instead
    // of a bogus comment. Set before each token; html5lib's tests leave it false.
    void setCdataAllowed(bool allowed) {
        cdataAllowed = allowed;
    }

    // The absolute offset of the '<' that began the last tag token, counted as the input stream counts (CR LF as
    // one): the head scan's 1024-byte limit applies where a tag starts.
    std::size_t tagStartOffset() const {
        return tagStart;
    }

    // Where the last tag token began, for a message about it: counted from the text kept, so asked only when one is
    // given (the tree builder's warnings), while that tag is being handled.
    SourcePosition tagStartPosition() const {
        return input.positionOf(tagStart);
    }

    // Parse errors are reported only when someone listens: positions are counted only then.
    void setErrorReporter(ErrorReporter reporter) {
        errorReporter = std::move(reporter);
    }

private:
    // Runs the state machine until a token other than characters is emitted or the input runs out.
    void run();
    // Consumes the next input character into currentCharacter, or returns false when the input ran out.
    bool consumeNext();
    void reportInputStreamErrors(char32_t codePoint, std::size_t offset);
    void step(char32_t character);

    void error(ParseError parseError);
    void errorAt(ParseError parseError, std::size_t offset);
    // Where the spec's next input character is: the current one when it is to be reconsumed.
    std::size_t nextCharacterOffset() const;

    void emitCharacter(char32_t character);
    void emitCurrentToken();
    void emitEndOfFile();
    void reconsumeIn(State newState);
    // The current character starts a lookahead that needs more input: it is read again when more arrives.
    void waitForInput();

    void startTag(TokenType type);
    void startAttribute();
    void leaveAttributeName();
    void appendToAttributeName(char32_t character);
    void appendToAttributeValue(char32_t character);
    void appendTo(std::u16string& text, char32_t character);
    void startComment(std::u16string_view data);
    void startDoctype();
    void convertTemporaryBufferToComment();
    // Whether the return state is an attribute value's, the spec's "consumed as part of an attribute".
    bool consumedAsPartOfAttribute() const;
    void flushCodePointsConsumedAsACharacterReference();
    void startCharacterReference(State returnTo);
    void finishNamedCharacterReference();

    // https://html.spec.whatwg.org/multipage/parsing.html#appropriate-end-tag-token
    bool isAppropriateEndTag() const;

    void dataState(char32_t character);
    void rcdataState(char32_t character);
    // RAWTEXT and script data: text up to a less-than sign, with no character references.
    void rawTextState(char32_t character, State lessThanSign);
    void plaintextState(char32_t character);
    void tagOpenState(char32_t character);
    void endTagOpenState(char32_t character);
    void tagNameState(char32_t character);
    // The less-than sign, end tag open and end tag name states of RCDATA, RAWTEXT and script data: the spec writes
    // them out for each, differing only in the states they go to; text is the state they fall back to.
    void textLessThanSignState(char32_t character, State endTagOpen, State text);
    void textEndTagOpenState(char32_t character, State endTagName, State text);
    void textEndTagNameState(char32_t character, State text);
    void scriptDataLessThanSignState(char32_t character);
    // Script data escape start and escape start dash: a dash goes to onDash, anything else back to script data.
    void scriptDataEscapeStartState(char32_t character, State onDash);
    // Escaped and double-escaped script data, the text inside <!-- -->; double escaped after a <script> in there,
    // where </script> does not end the script.
    void scriptDataEscapedState(char32_t character, bool doubleEscaped);
    // The escaped and double-escaped dash and dash dash states: after one dash, or after two or more.
    void scriptDataEscapedDashState(char32_t character, bool doubleEscaped, bool afterTwoDashes);
    void scriptDataEscapedLessThanSignState(char32_t character);
    void scriptDataDoubleEscapedLessThanSignState(char32_t character);
    // Double escape start and end: reads a tag name after <, or </, into the temporary buffer; "script" goes to
    // ifScript, any other name and anything else to otherwise.
    void scriptDataDoubleEscapeBoundaryState(char32_t character, State ifScript, State otherwise);
    void beforeAttributeNameState(char32_t character);
    void attributeNameState(char32_t character);
    void afterAttributeNameState(char32_t character);
    void beforeAttributeValueState(char32_t character);
    void attributeValueQuotedState(char32_t character, char32_t quote);
    void attributeValueUnquotedState(char32_t character);
    void afterAttributeValueQuotedState(char32_t character);
    void selfClosingStartTagState(char32_t character);
    void bogusCommentState(char32_t character);
    // Reads ahead instead of consuming one character; false when it needs more input.
    bool markupDeclarationOpenState();
    void commentStartState(char32_t character);
    void commentStartDashState(char32_t character);
    void commentState(char32_t character);
    void commentLessThanSignState(char32_t character);
    void commentLessThanSignBangState(char32_t character);
    void commentLessThanSignBangDashState(char32_t character);
    void commentLessThanSignBangDashDashState(char32_t character);
    void commentEndDashState(char32_t character);
    void commentEndState(char32_t character);
    void commentEndBangState(char32_t character);
    void doctypeState(char32_t character);
    void beforeDoctypeNameState(char32_t character);
    void doctypeNameState(char32_t character);
    void afterDoctypeNameState(char32_t character);
    void afterDoctypeKeywordState(char32_t character, bool isPublic);
    void beforeDoctypeIdentifierState(char32_t character, bool isPublic);
    void doctypeIdentifierQuotedState(char32_t character, char32_t quote, bool isPublic);
    void afterDoctypePublicIdentifierState(char32_t character);
    void betweenDoctypePublicAndSystemIdentifiersState(char32_t character);
    void afterDoctypeSystemIdentifierState(char32_t character);
    void bogusDoctypeState(char32_t character);
    void cdataSectionState(char32_t character);
    void cdataSectionBracketState(char32_t character);
    void cdataSectionEndState(char32_t character);
    void processingInstructionOpenState(char32_t character);
    void processingInstructionTargetState(char32_t character);
    void afterProcessingInstructionTargetState(char32_t character);
    void processingInstructionDataState(char32_t character);
    void processingInstructionQuestionableState(char32_t character);
    void characterReferenceState(char32_t character);
    void namedCharacterReferenceState(char32_t character);
    void ambiguousAmpersandState(char32_t character);
    void numericCharacterReferenceState(char32_t character);
    void hexadecimalCharacterReferenceStartState(char32_t character);
    void hexadecimalCharacterReferenceState(char32_t character);
    void decimalCharacterReferenceState(char32_t character);
    // Consumes nothing, as markupDeclarationOpenState.
    void numericCharacterReferenceEndState();

    InputStream input;
    State state = State::data;
    ErrorReporter errorReporter;

    // The current input character and its offset; reconsume reads it again instead of the next one.
    char32_t currentCharacter = 0;
    std::size_t currentOffset = 0;
    bool reconsume = false;
    std::size_t tagStart = 0;
    // The offset past the last character checked for input stream errors, so a character read again is not reported
    // again.
    std::size_t checkedUpTo = 0;
    bool needsInput = false;

    // The token being built, and whether it has been emitted and waits to be handed out after the characters.
    Token current;
    bool currentEmitted = false;
    // Characters emitted and not yet handed out, joined into one token.
    Token characters = Token{.type = TokenType::character, .name = {}, .attributes = {}, .data = {}, .doctype = {}};
    bool charactersHandedOut = false;
    Token endOfFile;
    bool endOfFileEmitted = false;

    // The attribute the attribute states append to: the last on current, or a duplicate kept aside, which the spec
    // removes from the token but keeps as the current attribute.
    Attribute* currentAttribute = nullptr;
    Attribute duplicateAttribute;

    std::u16string temporaryBuffer;
    std::u16string lastStartTagName;
    bool cdataAllowed = false;
    // Where the processing instruction token was created, where its end-of-file error is placed.
    std::size_t processingInstructionStart = 0;

    // The character reference states': where they return to, the code a numeric one builds, and for a named one the
    // name read so far and where it began. Text from there on is kept until the name is decided, since deciding may
    // go back to just after the longest name (or to its start when none matched).
    State returnState = State::data;
    std::uint32_t characterReferenceCode = 0;
    NamedCharacterReferenceMatcher matcher;
    std::size_t nameStart = 0;
    bool readingName = false;
};

} // namespace html
