#pragma once

#include "html/parse_error.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace html {

enum class Lookahead { match, mismatch, needMore };

// https://html.spec.whatwg.org/multipage/parsing.html#preprocessing-the-input-stream: the tokenizer's input as it
// arrives in chunks, newlines normalized, read one code point at a time. Offsets are absolute, in UTF-16 code units
// from the stream's start, so they stay valid after consumed text is dropped.
class InputStream {
public:
    // Appends a chunk, normalizing newlines as Infra's https://infra.spec.whatwg.org/#normalize-newlines: CRLF and lone
    // CR become LF. A CR ending a chunk becomes LF at once and a LF starting the next is dropped, so nothing waits.
    void append(std::u16string_view text);

    // No more chunks: the end of the input is now the end-of-file character.
    void close();

    bool closed() const {
        return isClosed;
    }

    // Whether a whole code point waits to be consumed. A high surrogate ending an open stream waits for its partner.
    bool hasNext() const;

    // The next code point without consuming it; hasNext() must be true.
    char32_t peek() const;

    // Consumes the next code point; hasNext() must be true. A lone surrogate is itself.
    char32_t consume();

    // How many code units wait to be consumed.
    std::size_t available() const {
        return text.size() - position;
    }

    // Whether the next units are word (ASCII), A to Z matched in either case when ignoringCase: needMore when what is
    // there so far matches the word's start and the stream is still open.
    Lookahead lookahead(std::u16string_view word, bool ignoringCase) const;

    // Consumes count code units the caller has checked are there (with lookahead).
    void skip(std::size_t count);

    // Makes the next input character the one at an absolute offset already consumed and not dropped: what was read
    // past it is read again.
    void rewindTo(std::size_t absoluteOffset);

    // The absolute offset of the next input character.
    std::size_t offset() const {
        return dropped + position;
    }

    // Where an absolute offset is. Offsets before the last dropText() are gone; asking for one is the caller's
    // mistake. Counts from the drop point, so callers ask only when an error is reported.
    SourcePosition positionOf(std::size_t absoluteOffset) const;

    // Drops text before an absolute offset the caller no longer needs, once enough has been consumed to make it worth
    // moving the rest: memory then grows with the text not yet consumed, not with the page.
    void dropText(std::size_t beforeOffset);

private:
    std::u16string text;
    std::size_t position = 0;
    std::size_t dropped = 0;
    // Where text[0] is, for positionOf.
    SourcePosition droppedPosition;
    bool isClosed = false;
    bool skipNextLineFeed = false;
};

} // namespace html
