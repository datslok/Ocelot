#include "css/tokenizer.h"

#include "base/ascii.h"
#include "base/utf16.h"

#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <system_error>

namespace css {

namespace {

// Preprocessing replaced every NUL, so 0 can stand for the spec's EOF code point.
constexpr char16_t endOfInput = 0;
constexpr char32_t maximumAllowedCodePoint = 0x10FFFF;

// https://drafts.csswg.org/css-syntax-3/#tokenizer-definitions
bool isDigit(char16_t unit) {
    return unit >= u'0' && unit <= u'9';
}

bool isHexDigit(char16_t unit) {
    return isDigit(unit) || (unit >= u'A' && unit <= u'F') || (unit >= u'a' && unit <= u'f');
}

std::uint32_t hexValue(char16_t unit) {
    if (isDigit(unit)) {
        return unit - u'0';
    }
    return (unit | 0x20) - u'a' + 10;
}

bool isLetter(char16_t unit) {
    return (unit >= u'A' && unit <= u'Z') || (unit >= u'a' && unit <= u'z');
}

bool isNewline(char16_t unit) {
    return unit == u'\n';
}

bool isWhitespace(char16_t unit) {
    return unit == u'\n' || unit == u'\t' || unit == u' ';
}

bool isNonPrintable(char16_t unit) {
    return unit <= 0x08 || unit == 0x0B || (unit >= 0x0E && unit <= 0x1F) || unit == 0x7F;
}

// https://drafts.csswg.org/css-syntax-3/#non-ascii-ident-code-point, on code units. A surrogate is half of a code
// point past U+FFFF (preprocessing left none alone), every one of which is an ident code point: so D800 to DFFF join
// the spec's 3001 to D7FF.
bool isNonAsciiIdent(char16_t unit) {
    return unit == 0xB7 || (unit >= 0xC0 && unit <= 0xD6) || (unit >= 0xD8 && unit <= 0xF6) ||
           (unit >= 0xF8 && unit <= 0x37D) || (unit >= 0x37F && unit <= 0x1FFF) || unit == 0x200C || unit == 0x200D ||
           unit == 0x203F || unit == 0x2040 || (unit >= 0x2070 && unit <= 0x218F) ||
           (unit >= 0x2C00 && unit <= 0x2FEF) || (unit >= 0x3001 && unit <= 0xDFFF) ||
           (unit >= 0xF900 && unit <= 0xFDCF) || (unit >= 0xFDF0 && unit <= 0xFFFD);
}

bool isIdentStart(char16_t unit) {
    return isLetter(unit) || isNonAsciiIdent(unit) || unit == u'_';
}

bool isIdentCodePoint(char16_t unit) {
    return isIdentStart(unit) || isDigit(unit) || unit == u'-';
}

// https://drafts.csswg.org/css-syntax-3/#starts-with-a-valid-escape
bool isValidEscape(char16_t first, char16_t second) {
    return first == u'\\' && !isNewline(second);
}

// https://drafts.csswg.org/css-syntax-3/#would-start-an-identifier
bool wouldStartIdentSequence(char16_t first, char16_t second, char16_t third) {
    if (first == u'-') {
        return isIdentStart(second) || second == u'-' || isValidEscape(second, third);
    }
    if (isIdentStart(first)) {
        return true;
    }
    return isValidEscape(first, second);
}

// https://drafts.csswg.org/css-syntax-3/#starts-with-a-number
bool wouldStartNumber(char16_t first, char16_t second, char16_t third) {
    if (first == u'+' || first == u'-') {
        return isDigit(second) || (second == u'.' && isDigit(third));
    }
    if (first == u'.') {
        return isDigit(second);
    }
    return isDigit(first);
}

// https://drafts.csswg.org/css-syntax-3/#starts-a-unicode-range
bool wouldStartUnicodeRange(char16_t first, char16_t second, char16_t third) {
    return (first == u'U' || first == u'u') && second == u'+' && (third == u'?' || isHexDigit(third));
}

// The spec's input stream at a position, running its consume steps. With a sink, the steps also append the value
// they read (decoded) to it: how a token's value is read again on request.
class Cursor {
public:
    Cursor(std::u16string_view text, std::size_t position, std::u16string* sink = nullptr)
        : text(text), position(position), sink(sink) {}

    std::size_t offset() const {
        return position;
    }

    // https://drafts.csswg.org/css-syntax-3/#consume-token
    Token consumeToken(UnicodeRanges ranges);

    // https://drafts.csswg.org/css-syntax-3/#consume-name
    void consumeIdentSequence();

    // https://drafts.csswg.org/css-syntax-3/#consume-string-token, the opening quote consumed.
    Token consumeStringToken(std::size_t start, char16_t ending);

    // https://drafts.csswg.org/css-syntax-3/#consume-url-token, "url(" and the whitespace before the value consumed.
    Token consumeUrlToken(std::size_t start);

    // https://drafts.csswg.org/css-syntax-3/#consume-unicode-range-token, the range read as well as consumed.
    UnicodeRange consumeUnicodeRange();

    // Consumes the ident sequence starting here: whether its value is name, ASCII case-insensitively. A cursor
    // without a sink.
    bool identSequenceIs(std::u16string_view name);

    // Skips "url(" and the whitespace before a url token's value, as consumeIdentLikeToken does.
    void skipUrlOpening();

private:
    char16_t peek(std::size_t ahead = 0) const {
        const std::size_t at = position + ahead;
        return at < text.size() ? text[at] : endOfInput;
    }

    // Consumes the next code unit; at the end, consumes nothing and returns endOfInput.
    char16_t consume() {
        const char16_t unit = peek();
        if (position < text.size()) {
            ++position;
        }
        return unit;
    }

    void skip(std::size_t count) {
        position += count;
    }

    void append(char16_t unit) {
        if (sink != nullptr) {
            sink->push_back(unit);
        }
    }

    void appendCodePoint(char32_t codePoint);

    Token finish(TokenType type, std::size_t start, std::uint8_t flags = 0, std::size_t unitStart = 0) const;

    // Whether the text from start here, consumed as an ident sequence, has value name: a slice when nothing was
    // escaped, so most names are compared without a copy.
    bool consumedNameIs(std::size_t start, std::u16string_view name) const;

    void consumeComments();
    Token consumeNumericToken(std::size_t start);
    std::uint8_t consumeNumber();
    Token consumeIdentLikeToken(std::size_t start);
    char32_t consumeEscapedCodePoint();
    void consumeBadUrlRemnants();

    std::u16string_view text;
    std::size_t position;
    std::u16string* sink;
    // An escape (or a string's line continuation) was read since the token started.
    bool escaped = false;
};

void Cursor::appendCodePoint(char32_t codePoint) {
    if (sink != nullptr) {
        base::appendUtf16(codePoint, *sink);
    }
}

Token Cursor::finish(TokenType type, std::size_t start, std::uint8_t flags, std::size_t unitStart) const {
    // Offsets fit: the tokenizer refuses text past maxTextLength.
    return {.type = type,
            .flags = static_cast<std::uint8_t>(flags | (escaped ? TokenFlag::escaped : 0)),
            .start = static_cast<std::uint32_t>(start),
            .end = static_cast<std::uint32_t>(position),
            .unitStart = static_cast<std::uint32_t>(unitStart)};
}

Token Cursor::consumeToken(UnicodeRanges ranges) {
    consumeComments();
    escaped = false;
    const std::size_t start = position;
    const char16_t first = peek();
    if (first == endOfInput) {
        return finish(TokenType::endOfFile, start);
    }
    if (isWhitespace(first)) {
        while (isWhitespace(peek())) {
            skip(1);
        }
        return finish(TokenType::whitespace, start);
    }
    // Cases that reconsume the current code point look before consuming it.
    switch (first) {
    case u'"':
    case u'\'':
        skip(1);
        return consumeStringToken(start, first);
    case u'#':
        skip(1);
        if (isIdentCodePoint(peek()) || isValidEscape(peek(), peek(1))) {
            const std::uint8_t flags = wouldStartIdentSequence(peek(), peek(1), peek(2)) ? TokenFlag::idHash : 0;
            consumeIdentSequence();
            return finish(TokenType::hash, start, flags);
        }
        return finish(TokenType::delim, start);
    case u'(':
        skip(1);
        return finish(TokenType::openParenthesis, start);
    case u')':
        skip(1);
        return finish(TokenType::closeParenthesis, start);
    case u'+':
    case u'.':
        if (wouldStartNumber(first, peek(1), peek(2))) {
            return consumeNumericToken(start);
        }
        skip(1);
        return finish(TokenType::delim, start);
    case u',':
        skip(1);
        return finish(TokenType::comma, start);
    case u'-':
        if (wouldStartNumber(first, peek(1), peek(2))) {
            return consumeNumericToken(start);
        }
        if (peek(1) == u'-' && peek(2) == u'>') {
            skip(3);
            return finish(TokenType::cdc, start);
        }
        if (wouldStartIdentSequence(first, peek(1), peek(2))) {
            return consumeIdentLikeToken(start);
        }
        skip(1);
        return finish(TokenType::delim, start);
    case u':':
        skip(1);
        return finish(TokenType::colon, start);
    case u';':
        skip(1);
        return finish(TokenType::semicolon, start);
    case u'<':
        skip(1);
        if (peek() == u'!' && peek(1) == u'-' && peek(2) == u'-') {
            skip(3);
            return finish(TokenType::cdo, start);
        }
        return finish(TokenType::delim, start);
    case u'@':
        skip(1);
        if (wouldStartIdentSequence(peek(), peek(1), peek(2))) {
            consumeIdentSequence();
            return finish(TokenType::atKeyword, start);
        }
        return finish(TokenType::delim, start);
    case u'[':
        skip(1);
        return finish(TokenType::openSquare, start);
    case u'\\':
        if (isValidEscape(first, peek(1))) {
            return consumeIdentLikeToken(start);
        }
        // A parse error.
        skip(1);
        return finish(TokenType::delim, start);
    case u']':
        skip(1);
        return finish(TokenType::closeSquare, start);
    case u'{':
        skip(1);
        return finish(TokenType::openCurly, start);
    case u'}':
        skip(1);
        return finish(TokenType::closeCurly, start);
    case u'U':
    case u'u':
        if (ranges == UnicodeRanges::allowed && wouldStartUnicodeRange(first, peek(1), peek(2))) {
            consumeUnicodeRange();
            return finish(TokenType::unicodeRange, start);
        }
        return consumeIdentLikeToken(start);
    default:
        break;
    }
    if (isDigit(first)) {
        return consumeNumericToken(start);
    }
    if (isIdentStart(first)) {
        return consumeIdentLikeToken(start);
    }
    skip(1);
    return finish(TokenType::delim, start);
}

// https://drafts.csswg.org/css-syntax-3/#consume-comment: an unclosed comment runs to the end (a parse error).
void Cursor::consumeComments() {
    while (peek() == u'/' && peek(1) == u'*') {
        const std::size_t close = text.find(u"*/", position + 2);
        position = close == std::u16string_view::npos ? text.size() : close + 2;
    }
}

// https://drafts.csswg.org/css-syntax-3/#consume-numeric-token
Token Cursor::consumeNumericToken(std::size_t start) {
    const std::uint8_t flags = consumeNumber();
    if (wouldStartIdentSequence(peek(), peek(1), peek(2))) {
        const std::size_t unitStart = position;
        consumeIdentSequence();
        return finish(TokenType::dimension, start, flags, unitStart);
    }
    if (peek() == u'%') {
        skip(1);
        return finish(TokenType::percentage, start, flags);
    }
    return finish(TokenType::number, start, flags);
}

// https://drafts.csswg.org/css-syntax-3/#consume-number: consumes the number and returns its type flag; the value is
// read from the text when asked (numericValue).
std::uint8_t Cursor::consumeNumber() {
    std::uint8_t flags = 0;
    // Step 2: the sign.
    if (peek() == u'+' || peek() == u'-') {
        skip(1);
    }
    // Step 3.
    while (isDigit(peek())) {
        skip(1);
    }
    // Step 4: a fraction.
    if (peek() == u'.' && isDigit(peek(1))) {
        skip(1);
        while (isDigit(peek())) {
            skip(1);
        }
        flags = TokenFlag::numberType;
    }
    // Step 5: an exponent.
    const char16_t afterE = peek(1);
    const bool signedExponent = (afterE == u'+' || afterE == u'-') && isDigit(peek(2));
    if ((peek() == u'E' || peek() == u'e') && (isDigit(afterE) || signedExponent)) {
        skip(signedExponent ? 2 : 1);
        while (isDigit(peek())) {
            skip(1);
        }
        flags = TokenFlag::numberType;
    }
    return flags;
}

// https://drafts.csswg.org/css-syntax-3/#consume-ident-like-token
Token Cursor::consumeIdentLikeToken(std::size_t start) {
    consumeIdentSequence();
    if (peek() == u'(' && consumedNameIs(start, u"url")) {
        skip(1);
        while (isWhitespace(peek()) && isWhitespace(peek(1))) {
            skip(1);
        }
        const auto isQuote = [](char16_t unit) { return unit == u'"' || unit == u'\''; };
        if (isQuote(peek()) || (isWhitespace(peek()) && isQuote(peek(1)))) {
            return finish(TokenType::function, start);
        }
        return consumeUrlToken(start);
    }
    if (peek() == u'(') {
        skip(1);
        return finish(TokenType::function, start);
    }
    return finish(TokenType::ident, start);
}

Token Cursor::consumeStringToken(std::size_t start, char16_t ending) {
    while (true) {
        const char16_t unit = consume();
        if (unit == ending) {
            return finish(TokenType::string, start);
        }
        if (unit == endOfInput) {
            // A parse error; the string is returned.
            return finish(TokenType::string, start);
        }
        if (isNewline(unit)) {
            // A parse error: the newline is reconsumed.
            --position;
            return finish(TokenType::badString, start);
        }
        if (unit != u'\\') {
            append(unit);
            continue;
        }
        if (peek() == endOfInput) {
            continue;
        }
        if (isNewline(peek())) {
            skip(1);
            escaped = true;
            continue;
        }
        appendCodePoint(consumeEscapedCodePoint());
    }
}

Token Cursor::consumeUrlToken(std::size_t start) {
    // Step 2.
    while (isWhitespace(peek())) {
        skip(1);
    }
    // Step 3.
    while (true) {
        const char16_t unit = consume();
        if (unit == u')') {
            return finish(TokenType::url, start);
        }
        if (unit == endOfInput) {
            // A parse error.
            return finish(TokenType::url, start);
        }
        if (isWhitespace(unit)) {
            while (isWhitespace(peek())) {
                skip(1);
            }
            if (peek() == u')' || peek() == endOfInput) {
                consume();
                return finish(TokenType::url, start);
            }
            consumeBadUrlRemnants();
            return finish(TokenType::badUrl, start);
        }
        if (unit == u'"' || unit == u'\'' || unit == u'(' || isNonPrintable(unit)) {
            // A parse error.
            consumeBadUrlRemnants();
            return finish(TokenType::badUrl, start);
        }
        if (unit == u'\\') {
            if (isValidEscape(unit, peek())) {
                appendCodePoint(consumeEscapedCodePoint());
                continue;
            }
            // A parse error.
            consumeBadUrlRemnants();
            return finish(TokenType::badUrl, start);
        }
        append(unit);
    }
}

// https://drafts.csswg.org/css-syntax-3/#consume-escaped-code-point, the backslash consumed.
char32_t Cursor::consumeEscapedCodePoint() {
    escaped = true;
    const char16_t unit = consume();
    if (isHexDigit(unit)) {
        // At most 6 digits, so the value fits.
        std::uint32_t value = hexValue(unit);
        for (int count = 1; count < 6 && isHexDigit(peek()); ++count) {
            value = value * 16 + hexValue(consume());
        }
        if (isWhitespace(peek())) {
            skip(1);
        }
        if (value == 0 || base::isSurrogate(value) || value > maximumAllowedCodePoint) {
            return base::replacementCharacter;
        }
        return value;
    }
    if (unit == endOfInput) {
        // A parse error.
        return base::replacementCharacter;
    }
    // A code point past U+FFFF returns its high surrogate; the low one follows as a unit of its own (an ident code
    // unit, a string's or a url's), so the text is the same as returning the pair whole.
    return unit;
}

void Cursor::consumeIdentSequence() {
    while (true) {
        const char16_t unit = peek();
        if (isIdentCodePoint(unit)) {
            append(unit);
            skip(1);
        } else if (isValidEscape(unit, peek(1))) {
            skip(1);
            appendCodePoint(consumeEscapedCodePoint());
        } else {
            return;
        }
    }
}

UnicodeRange Cursor::consumeUnicodeRange() {
    // Step 1: "U+".
    skip(2);
    // Step 2: up to 6 hex digits, then question marks up to 6 in all.
    std::uint32_t low = 0;
    std::uint32_t high = 0;
    int length = 0;
    for (; length < 6 && isHexDigit(peek()); ++length) {
        const std::uint32_t digit = hexValue(consume());
        low = low * 16 + digit;
        high = high * 16 + digit;
    }
    bool questionMarks = false;
    for (; length < 6 && peek() == u'?'; ++length) {
        skip(1);
        low = low * 16;
        high = high * 16 + 15;
        questionMarks = true;
    }
    // Step 3: question marks are 0 at the start, F at the end.
    if (questionMarks) {
        return {.start = low, .end = high};
    }
    // Step 4.
    if (peek() == u'-' && isHexDigit(peek(1))) {
        skip(1);
        std::uint32_t end = 0;
        for (int count = 0; count < 6 && isHexDigit(peek()); ++count) {
            end = end * 16 + hexValue(consume());
        }
        return {.start = low, .end = end};
    }
    return {.start = low, .end = low};
}

// https://drafts.csswg.org/css-syntax-3/#consume-remnants-of-bad-url
void Cursor::consumeBadUrlRemnants() {
    while (true) {
        const char16_t unit = consume();
        if (unit == u')' || unit == endOfInput) {
            return;
        }
        if (isValidEscape(unit, peek())) {
            consumeEscapedCodePoint();
        }
    }
}

bool Cursor::identSequenceIs(std::u16string_view name) {
    const std::size_t start = position;
    consumeIdentSequence();
    return consumedNameIs(start, name);
}

bool Cursor::consumedNameIs(std::size_t start, std::u16string_view name) const {
    if (!escaped) {
        return base::equalsIgnoringAsciiCase(text.substr(start, position - start), name);
    }
    std::u16string decoded;
    Cursor(text, start, &decoded).consumeIdentSequence();
    return base::equalsIgnoringAsciiCase(decoded, name);
}

void Cursor::skipUrlOpening() {
    consumeIdentSequence();
    skip(1);
    while (isWhitespace(peek())) {
        skip(1);
    }
}

} // namespace

Tokenizer::Tokenizer(std::u16string_view preprocessedText) : input(preprocessedText) {
    if (input.size() > maxTextLength) {
        throw std::length_error("CSS text past the tokenizer's 32-bit offsets");
    }
}

Token Tokenizer::next(UnicodeRanges ranges) {
    Cursor cursor(input, position);
    const Token token = cursor.consumeToken(ranges);
    position = cursor.offset();
    return token;
}

void Tokenizer::rewindTo(std::size_t offset) {
    if (offset > input.size()) {
        throw std::out_of_range("a CSS tokenizer offset past its text");
    }
    position = offset;
}

std::u16string Tokenizer::value(const Token& token) const {
    std::u16string result;
    switch (token.type) {
    case TokenType::ident:
    case TokenType::function:
        Cursor(input, token.start, &result).consumeIdentSequence();
        return result;
    case TokenType::atKeyword:
    case TokenType::hash:
        Cursor(input, token.start + 1, &result).consumeIdentSequence();
        return result;
    case TokenType::string:
        Cursor(input, token.start + 1, &result).consumeStringToken(token.start, input[token.start]);
        return result;
    case TokenType::url: {
        Cursor cursor(input, token.start);
        cursor.skipUrlOpening();
        Cursor(input, cursor.offset(), &result).consumeUrlToken(token.start);
        return result;
    }
    default:
        throw std::logic_error("a CSS token without a string value");
    }
}

bool Tokenizer::valueIs(const Token& token, std::u16string_view name) const {
    switch (token.type) {
    case TokenType::ident:
    case TokenType::function:
        return Cursor(input, token.start).identSequenceIs(name);
    case TokenType::atKeyword:
        return Cursor(input, token.start + 1).identSequenceIs(name);
    default:
        throw std::logic_error("a CSS token without a name");
    }
}

std::u16string_view Tokenizer::numericText(const Token& token) const {
    switch (token.type) {
    case TokenType::number:
        return input.substr(token.start, token.end - token.start);
    case TokenType::percentage:
        return input.substr(token.start, token.end - 1 - token.start);
    case TokenType::dimension:
        return input.substr(token.start, token.unitStart - token.start);
    default:
        throw std::logic_error("a CSS token without a number");
    }
}

// Step 6 of https://drafts.csswg.org/css-syntax-3/#consume-number: the number part times 10 to the exponent, read
// as one decimal number and rounded once, as from_chars does.
double Tokenizer::numericValue(const Token& token) const {
    const std::u16string_view text = numericText(token);
    // Only ASCII signs, digits, '.' and 'e' make a number.
    std::string ascii(text.begin(), text.end());
    const std::size_t skipped = ascii.starts_with('+') ? 1 : 0;
    double value = 0;
    const auto [end, error] = std::from_chars(ascii.data() + skipped, ascii.data() + ascii.size(), value);
    if (error == std::errc::result_out_of_range) {
        // Too large or too small for a double: infinite or zero, by the exponent's sign.
        const std::size_t exponent = ascii.find_first_of("eE");
        const bool tiny = exponent != std::string::npos && ascii.find('-', exponent) != std::string::npos;
        const double magnitude = tiny ? 0.0 : std::numeric_limits<double>::infinity();
        return ascii.starts_with('-') ? -magnitude : magnitude;
    }
    if (error != std::errc() || end != ascii.data() + ascii.size()) {
        throw std::logic_error("a CSS numeric token whose text is not a number");
    }
    return value;
}

std::u16string Tokenizer::unit(const Token& token) const {
    if (token.type != TokenType::dimension) {
        throw std::logic_error("a CSS token without a unit");
    }
    std::u16string result;
    Cursor(input, token.unitStart, &result).consumeIdentSequence();
    return result;
}

UnicodeRange Tokenizer::unicodeRange(const Token& token) const {
    if (token.type != TokenType::unicodeRange) {
        throw std::logic_error("a CSS token without a range");
    }
    return Cursor(input, token.start).consumeUnicodeRange();
}

} // namespace css
