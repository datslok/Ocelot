#include "base/utf8.h"

#include "base/utf16.h"

#include <cstdint>
#include <stdexcept>

namespace base {

// https://encoding.spec.whatwg.org/#utf-8-encoder, steps 3 to 6: the lead byte carries the length (its "offset"),
// then six bits per continuation byte, highest first.
void appendUtf8(char32_t codePoint, std::string& out) {
    if (isSurrogate(codePoint) || codePoint > 0x10FFFF) {
        throw std::invalid_argument("appendUtf8: not a Unicode scalar value");
    }
    if (codePoint <= 0x7F) {
        out.push_back(static_cast<char>(codePoint));
        return;
    }
    int count = 0;
    std::uint8_t offset = 0;
    if (codePoint <= 0x7FF) {
        count = 1;
        offset = 0xC0;
    } else if (codePoint <= 0xFFFF) {
        count = 2;
        offset = 0xE0;
    } else {
        count = 3;
        offset = 0xF0;
    }
    out.push_back(static_cast<char>((codePoint >> (6 * count)) + offset));
    for (int shift = 6 * (count - 1); shift >= 0; shift -= 6) {
        out.push_back(static_cast<char>(0x80 | ((codePoint >> shift) & 0x3F)));
    }
}

std::string encodeUtf8(std::u32string_view codePoints) {
    std::string out;
    for (char32_t codePoint : codePoints) {
        appendUtf8(codePoint, out);
    }
    return out;
}

std::string encodeUtf8(std::u16string_view codeUnits) {
    std::string out;
    for (std::size_t position = 0; position < codeUnits.size();) {
        const CodePointRead read = codePointAt(codeUnits, position);
        appendUtf8(isSurrogate(read.codePoint) ? char32_t{0xFFFD} : read.codePoint, out);
        position += read.length;
    }
    return out;
}

} // namespace base
