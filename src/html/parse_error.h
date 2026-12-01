#pragma once

#include <cstddef>
#include <string_view>

namespace html {

// The parse errors the spec names (https://html.spec.whatwg.org/multipage/parsing.html#parse-errors), in its table's
// order. A page's errors are never thrown: the parser recovers as the spec says and reports them to whoever listens.
enum class ParseError {
    abruptClosingOfEmptyComment,
    abruptDoctypePublicIdentifier,
    abruptDoctypeSystemIdentifier,
    absenceOfDigitsInNumericCharacterReference,
    cdataInHtmlContent,
    characterReferenceOutsideUnicodeRange,
    controlCharacterInInputStream,
    controlCharacterReference,
    disallowedProcessingInstructionTarget,
    duplicateAttribute,
    endTagWithAttributes,
    endTagWithTrailingSolidus,
    eofBeforeTagName,
    eofInCdata,
    eofInComment,
    eofInDoctype,
    eofInProcessingInstruction,
    eofInScriptHtmlCommentLikeText,
    eofInTag,
    incorrectlyClosedComment,
    incorrectlyOpenedComment,
    invalidCharacterSequenceAfterDoctypeName,
    invalidFirstCharacterOfProcessingInstructionTarget,
    invalidFirstCharacterOfTagName,
    invalidProcessingInstructionTarget,
    missingAttributeValue,
    missingDoctypeName,
    missingDoctypePublicIdentifier,
    missingDoctypeSystemIdentifier,
    missingEndTagName,
    missingQuoteBeforeDoctypePublicIdentifier,
    missingQuoteBeforeDoctypeSystemIdentifier,
    missingSemicolonAfterCharacterReference,
    missingWhitespaceAfterDoctypePublicKeyword,
    missingWhitespaceAfterDoctypeSystemKeyword,
    missingWhitespaceBeforeDoctypeName,
    missingWhitespaceBetweenAttributes,
    missingWhitespaceBetweenDoctypePublicAndSystemIdentifiers,
    nestedComment,
    noncharacterCharacterReference,
    noncharacterInInputStream,
    nonVoidHtmlElementStartTagWithTrailingSolidus,
    nullCharacterReference,
    surrogateCharacterReference,
    surrogateInInputStream,
    unexpectedCharacterAfterDoctypeSystemIdentifier,
    unexpectedCharacterInAttributeName,
    unexpectedCharacterInUnquotedAttributeValue,
    unexpectedEqualsSignBeforeAttributeName,
    unexpectedNullCharacter,
    unexpectedSolidusInTag,
    unknownNamedCharacterReference,
};

// The spec's code for an error, as "eof-in-tag".
std::string_view parseErrorCode(ParseError error);

// Where an error is: 1-based, the column counted in UTF-16 code units since the line's start, as html5lib's tests
// count it (a character past U+FFFF is two columns). The end of the input is one past its last character.
struct SourcePosition {
    std::size_t line = 1;
    std::size_t column = 1;

    bool operator==(const SourcePosition&) const = default;
};

// Not the spec's: what the parser ignores on purpose and a page's author should hear of, as Firefox's console tells.
enum class ParseWarning {
    // A <meta> names an encoding the head scan did not find in time, so it is ignored (Firefox's EncMetaTooLate).
    encodingDeclaredTooLate,
};

} // namespace html
