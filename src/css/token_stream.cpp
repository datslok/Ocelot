#include "css/token_stream.h"

#include <stdexcept>

namespace css {

TokenStream::TokenStream(std::u16string_view preprocessedText, UnicodeRanges ranges)
    : reader(preprocessedText), ranges(ranges) {}

const Token& TokenStream::nextToken() {
    if (cacheIsNext()) {
        return cached;
    }
    reader.rewindTo(position);
    cached = reader.next(ranges);
    cachedFrom = position;
    cachedTo = reader.offset();
    return cached;
}

Token TokenStream::consumeToken() {
    const Token token = nextToken();
    position = cachedTo;
    return token;
}

void TokenStream::discardToken() {
    if (!empty()) {
        position = cachedTo;
    }
}

void TokenStream::restoreMark() {
    if (marks.empty()) {
        throw std::logic_error("a CSS token stream's mark restored without one");
    }
    position = marks.back();
    marks.pop_back();
}

void TokenStream::discardMark() {
    if (marks.empty()) {
        throw std::logic_error("a CSS token stream's mark discarded without one");
    }
    marks.pop_back();
}

void TokenStream::discardWhitespace() {
    while (nextToken().type == TokenType::whitespace) {
        discardToken();
    }
}

} // namespace css
