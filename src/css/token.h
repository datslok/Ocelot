#pragma once

#include <cstdint>

namespace css {

// https://drafts.csswg.org/css-syntax-3/#tokenization: the 25 token types and the end of input.
enum class TokenType : std::uint8_t {
    ident,
    function,
    atKeyword,
    hash,
    string,
    badString,
    url,
    badUrl,
    delim,
    number,
    percentage,
    dimension,
    unicodeRange,
    whitespace,
    cdo,
    cdc,
    colon,
    semicolon,
    comma,
    openSquare,
    closeSquare,
    openParenthesis,
    closeParenthesis,
    openCurly,
    closeCurly,
    endOfFile,
};

// Token::flags' bits.
enum TokenFlag : std::uint8_t {
    // A hash token's type flag is "id" (else "unrestricted").
    idHash = 1,
    // A number or dimension token's type flag is "number" (else "integer"); percentages carry it too, for printing.
    numberType = 2,
    // The token's text holds an escape or a string's line continuation, so its value is not a plain slice.
    escaped = 4,
};

// A token as a range of the tokenizer's text: no value inside, read on request (css/tokenizer.h), as Ladybird's
// 16 bytes (docs/research/CSS_SYNTAX.md). Offsets are in UTF-16 code units of the preprocessed text.
struct Token {
    TokenType type = TokenType::endOfFile;
    std::uint8_t flags = 0;
    std::uint32_t start = 0;
    std::uint32_t end = 0;
    // A dimension's unit starts here; unused by other types.
    std::uint32_t unitStart = 0;

    bool has(TokenFlag flag) const {
        return (flags & flag) != 0;
    }
};

static_assert(sizeof(Token) == 16);

} // namespace css
