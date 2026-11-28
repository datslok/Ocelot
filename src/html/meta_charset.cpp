#include "html/meta_charset.h"

#include "base/ascii.h"
#include "encoding/get_encoding.h"

namespace html {

namespace {

constexpr std::string_view charsetWord = "charset";

// The first "charset" at or after position, in any ASCII case.
std::size_t findCharsetWord(std::string_view text, std::size_t position) {
    for (std::size_t at = position; at + charsetWord.size() <= text.size(); ++at) {
        if (base::equalsIgnoringAsciiCase(text.substr(at, charsetWord.size()), charsetWord)) {
            return at;
        }
    }
    return std::string_view::npos;
}

std::size_t skipAsciiWhitespace(std::string_view text, std::size_t position) {
    while (position < text.size() && base::isAsciiWhitespace(text[position])) {
        ++position;
    }
    return position;
}

} // namespace

std::optional<encoding::Encoding> extractEncodingFromMeta(std::string_view content) {
    // Step 1.
    std::size_t position = 0;
    while (true) {
        // Step 2, "loop": the next "charset", else nothing.
        const std::size_t found = findCharsetWord(content, position);
        if (found == std::string_view::npos) {
            return std::nullopt;
        }
        // Steps 3 and 4: whitespace, then "=", else search again from the character that is not one.
        position = skipAsciiWhitespace(content, found + charsetWord.size());
        if (position < content.size() && content[position] == '=') {
            break;
        }
    }
    // Step 5.
    position = skipAsciiWhitespace(content, position + 1);

    // Step 6: a quoted value up to its matching quote; an unmatched quote or nothing left is nothing.
    if (position == content.size()) {
        return std::nullopt;
    }
    const char next = content[position];
    if (next == '"' || next == '\'') {
        const std::size_t closing = content.find(next, position + 1);
        if (closing == std::string_view::npos) {
            return std::nullopt;
        }
        return encoding::getEncoding(content.substr(position + 1, closing - position - 1));
    }
    // Otherwise up to ASCII whitespace, ';' or the end.
    const std::size_t end = content.find_first_of("\t\n\f\r ;", position);
    return encoding::getEncoding(content.substr(position, end == std::string_view::npos ? end : end - position));
}

} // namespace html
