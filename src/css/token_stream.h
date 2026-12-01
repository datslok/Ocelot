#pragma once

#include "css/token.h"
#include "css/tokenizer.h"

#include <cstddef>
#include <string_view>
#include <vector>

namespace css {

/*
 * https://drafts.csswg.org/css-syntax-3/#css-token-stream, made on demand: the spec's index is an offset in the text,
 * where the next token's tokenizing starts, so a mark is an offset and restoring it rewinds the tokenizer
 * (docs/research/CSS_SYNTAX.md). The last token read is kept with the offset it was read from, so asking for the next
 * token again, or a rewind to just before it, does not tokenize it again (Firefox's cached token; Blink's no-op
 * restore, 3 to 4%). The spec's "process" is the parser's switch on nextToken().type. Reads text made by
 * css::preprocess, which must outlive the stream.
 */
class TokenStream {
public:
    explicit TokenStream(std::u16string_view preprocessedText, UnicodeRanges ranges = UnicodeRanges::notAllowed);

    // https://drafts.csswg.org/css-syntax-3/#token-stream-next-token: an end-of-file token past the end.
    const Token& nextToken();

    // https://drafts.csswg.org/css-syntax-3/#token-stream-empty
    bool empty() {
        return nextToken().type == TokenType::endOfFile;
    }

    // https://drafts.csswg.org/css-syntax-3/#token-stream-consume-a-token: the end-of-file token leaves the index
    // where it is, which reads the same as the spec's index past the end.
    Token consumeToken();

    // https://drafts.csswg.org/css-syntax-3/#token-stream-discard-a-token
    void discardToken();

    // https://drafts.csswg.org/css-syntax-3/#token-stream-mark
    void mark() {
        marks.push_back(position);
    }

    // https://drafts.csswg.org/css-syntax-3/#token-stream-restore-a-mark: throws std::logic_error without a mark.
    void restoreMark();

    // https://drafts.csswg.org/css-syntax-3/#token-stream-discard-a-mark: throws std::logic_error without a mark.
    void discardMark();

    // https://drafts.csswg.org/css-syntax-3/#token-stream-discard-whitespace
    void discardWhitespace();

    // https://drafts.csswg.org/css-syntax-3/#token-stream-index as an offset in the text: where the last consumed
    // token ended, so the text between two indexes is what the tokens between them were read from.
    std::size_t index() const {
        return position;
    }

    // For the tokens' values.
    const Tokenizer& tokenizer() const {
        return reader;
    }

private:
    // The cached token is the one starting at the index.
    bool cacheIsNext() const {
        return cachedFrom == position;
    }

    Tokenizer reader;
    UnicodeRanges ranges;
    std::size_t position = 0;
    std::vector<std::size_t> marks;
    Token cached;
    // The index the cached token was read from, and the tokenizer's offset after it; none at first.
    std::size_t cachedFrom = noCache;
    std::size_t cachedTo = 0;

    static constexpr std::size_t noCache = static_cast<std::size_t>(-1);
};

} // namespace css
