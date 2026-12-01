#pragma once

#include <cstddef>
#include <span>
#include <string>

namespace base {

// U+FFFD, what broken or forbidden input becomes.
constexpr char16_t replacementCharacter = 0xFFFD;

constexpr bool isHighSurrogate(char16_t unit) {
    return unit >= 0xD800 && unit <= 0xDBFF;
}

constexpr bool isLowSurrogate(char16_t unit) {
    return unit >= 0xDC00 && unit <= 0xDFFF;
}

constexpr bool isSurrogate(char32_t codePoint) {
    return codePoint >= 0xD800 && codePoint <= 0xDFFF;
}

// A code point read from UTF-16 and how many code units it took.
struct CodePointRead {
    char32_t codePoint = 0;
    std::size_t length = 0;

    bool operator==(const CodePointRead&) const = default;
};

// The code point starting at position, which must be inside text. A surrogate without its partner is read as itself,
// one code unit: each caller decides what it means (the line breaker classes it, the shaper replaces it).
constexpr CodePointRead codePointAt(std::span<const char16_t> text, std::size_t position) {
    const char16_t unit = text[position];
    if (isHighSurrogate(unit) && position + 1 < text.size() && isLowSurrogate(text[position + 1])) {
        const char32_t high = unit - 0xD800;
        const char32_t low = text[position + 1] - 0xDC00;
        return {.codePoint = 0x10000 + (high << 10) + low, .length = 2};
    }
    return {.codePoint = unit, .length = 1};
}

// A code point as UTF-16: one code unit below U+10000, else a surrogate pair (the Unicode Standard, section 3.9,
// D91). Callers pass scalar values or lone surrogates, which stay one unit; past U+10FFFF is the caller's mistake.
inline void appendUtf16(char32_t codePoint, std::u16string& out) {
    if (codePoint < 0x10000) {
        out.push_back(static_cast<char16_t>(codePoint));
        return;
    }
    const char32_t offset = codePoint - 0x10000;
    out.push_back(static_cast<char16_t>(0xD800 + (offset >> 10)));
    out.push_back(static_cast<char16_t>(0xDC00 + (offset & 0x3FF)));
}

} // namespace base
