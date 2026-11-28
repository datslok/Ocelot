#include "html/input_stream.h"

#include "base/ascii.h"
#include "base/utf16.h"

#include <algorithm>
#include <stdexcept>

namespace html {

namespace {

// Dropping consumed text moves what is left to the buffer's start: done only past this many units, so each unit is
// moved a bounded number of times.
constexpr std::size_t dropThreshold = 4096;

} // namespace

void InputStream::append(std::u16string_view chunk) {
    text.reserve(text.size() + chunk.size());
    for (const char16_t unit : chunk) {
        if (skipNextLineFeed) {
            skipNextLineFeed = false;
            if (unit == u'\n') {
                continue;
            }
        }
        if (unit == u'\r') {
            text.push_back(u'\n');
            skipNextLineFeed = true;
            continue;
        }
        text.push_back(unit);
    }
}

void InputStream::close() {
    isClosed = true;
}

bool InputStream::hasNext() const {
    if (position >= text.size()) {
        return false;
    }
    const bool lastUnit = position + 1 == text.size();
    return !(lastUnit && !isClosed && base::isHighSurrogate(text[position]));
}

char32_t InputStream::peek() const {
    return base::codePointAt(text, position).codePoint;
}

char32_t InputStream::consume() {
    const base::CodePointRead read = base::codePointAt(text, position);
    position += read.length;
    return read.codePoint;
}

Lookahead InputStream::lookahead(std::u16string_view word, bool ignoringCase) const {
    const std::size_t compared = std::min(word.size(), available());
    for (std::size_t index = 0; index < compared; ++index) {
        const char32_t unit = text[position + index];
        const char32_t expected = word[index];
        const bool same = ignoringCase ? base::asciiLower(unit) == base::asciiLower(expected) : unit == expected;
        if (!same) {
            return Lookahead::mismatch;
        }
    }
    if (compared == word.size()) {
        return Lookahead::match;
    }
    return isClosed ? Lookahead::mismatch : Lookahead::needMore;
}

void InputStream::skip(std::size_t count) {
    position += count;
}

void InputStream::rewindTo(std::size_t absoluteOffset) {
    if (absoluteOffset < dropped || absoluteOffset > offset()) {
        throw std::logic_error("InputStream::rewindTo: offset not consumed or already dropped");
    }
    position = absoluteOffset - dropped;
}

SourcePosition InputStream::positionOf(std::size_t absoluteOffset) const {
    if (absoluteOffset < dropped || absoluteOffset > offset() + available()) {
        throw std::logic_error("InputStream::positionOf: offset outside the text kept");
    }
    SourcePosition result = droppedPosition;
    for (std::size_t index = 0; index < absoluteOffset - dropped; ++index) {
        const char16_t unit = text[index];
        if (unit == u'\n') {
            ++result.line;
            result.column = 1;
        } else {
            ++result.column;
        }
    }
    return result;
}

void InputStream::dropText(std::size_t beforeOffset) {
    const std::size_t count = beforeOffset - dropped;
    if (count < dropThreshold || count > position) {
        return;
    }
    droppedPosition = positionOf(beforeOffset);
    text.erase(0, count);
    position -= count;
    dropped += count;
}

} // namespace html
