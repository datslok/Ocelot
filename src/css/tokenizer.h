#pragma once

#include "css/token.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace css {

// https://drafts.csswg.org/css-syntax-3/#consume-token's "unicode ranges allowed": off but where the unicode-range
// descriptor's value is read again from its text.
enum class UnicodeRanges : std::uint8_t { notAllowed, allowed };

// https://drafts.csswg.org/css-syntax-3/#unicode-range-token: inclusive; end before start is empty.
struct UnicodeRange {
    char32_t start = 0;
    char32_t end = 0;

    bool operator==(const UnicodeRange&) const = default;
};

/*
 * https://drafts.csswg.org/css-syntax-3/#tokenization: tokens made one at a time as the parser asks, as Blink, Firefox
 * and Ladybird do (docs/research/CSS_SYNTAX.md). Between tokens its whole state is an offset, so a parser's mark is
 * offset() and restoring it is rewindTo(). Tokens hold no values: each value is read on request by running the spec's
 * consume step again over the token's text, so escapes are decoded in one place. Reads text made by css::preprocess,
 * which must outlive the tokenizer. Parse errors are recovered from as the spec says and not reported.
 */
class Tokenizer {
public:
    // Token offsets are 32 bits: longer text is the caller's to refuse.
    static constexpr std::size_t maxTextLength = UINT32_MAX;

    // Throws std::length_error past maxTextLength.
    explicit Tokenizer(std::u16string_view preprocessedText);

    // https://drafts.csswg.org/css-syntax-3/#consume-token
    Token next(UnicodeRanges ranges = UnicodeRanges::notAllowed);

    std::size_t offset() const {
        return position;
    }

    // Makes the next token the one starting at offset, which a token started or ended at.
    void rewindTo(std::size_t offset);

    std::u16string_view text() const {
        return input;
    }

    // The value of an ident, function (its name), at-keyword, hash, string or url token, escapes decoded.
    std::u16string value(const Token& token) const;

    // Whether an ident, function or at-keyword token's value is name, ASCII case-insensitively
    // (https://infra.spec.whatwg.org/#ascii-case-insensitive); name is ASCII.
    bool valueIs(const Token& token, std::u16string_view name) const;

    // A delim token's code point: always one code unit, as every code point past U+FFFF starts an ident.
    char16_t delim(const Token& token) const {
        return input[token.start];
    }

    // A number, percentage or dimension token's numeric value (https://drafts.csswg.org/css-syntax-3/#consume-number,
    // its last step); infinite or 0 past a double's range.
    double numericValue(const Token& token) const;

    // A number, percentage or dimension token's number as written: its sign, digits and exponent.
    std::u16string_view numericText(const Token& token) const;

    // A dimension token's unit, escapes decoded.
    std::u16string unit(const Token& token) const;

    // A unicode-range token's range.
    UnicodeRange unicodeRange(const Token& token) const;

private:
    std::u16string_view input;
    std::size_t position = 0;
};

} // namespace css
