#pragma once

#include <cstddef>
#include <string_view>

namespace base {

// ASCII only, never the C locale (std::isalnum's and std::tolower's answers for bytes past 127 depend on it). Names
// as the Infra spec's (https://infra.spec.whatwg.org/#ascii-code-point).

constexpr bool isAsciiAlphanumeric(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
           (character >= '0' && character <= '9');
}

constexpr char asciiLower(char character) {
    return (character >= 'A' && character <= 'Z') ? static_cast<char>(character - 'A' + 'a') : character;
}

constexpr char asciiUpper(char character) {
    return (character >= 'a' && character <= 'z') ? static_cast<char>(character - 'a' + 'A') : character;
}

// https://infra.spec.whatwg.org/#ascii-whitespace: TAB, LF, FF, CR and SPACE.
constexpr bool isAsciiWhitespace(char character) {
    return character == '\t' || character == '\n' || character == '\f' || character == '\r' || character == ' ';
}

// https://infra.spec.whatwg.org/#ascii-case-insensitive: equal once A to Z are lowered, every other byte as it is.
constexpr bool equalsIgnoringAsciiCase(std::string_view first, std::string_view second) {
    if (first.size() != second.size()) {
        return false;
    }
    for (std::size_t index = 0; index < first.size(); ++index) {
        if (asciiLower(first[index]) != asciiLower(second[index])) {
            return false;
        }
    }
    return true;
}

// Code point forms, for text read as code points (the HTML tokenizer); the same names as Infra's.

constexpr bool isAsciiUpperAlpha(char32_t codePoint) {
    return codePoint >= 'A' && codePoint <= 'Z';
}

constexpr bool isAsciiLowerAlpha(char32_t codePoint) {
    return codePoint >= 'a' && codePoint <= 'z';
}

constexpr bool isAsciiAlpha(char32_t codePoint) {
    return isAsciiUpperAlpha(codePoint) || isAsciiLowerAlpha(codePoint);
}

constexpr bool isAsciiDigit(char32_t codePoint) {
    return codePoint >= '0' && codePoint <= '9';
}

constexpr bool isAsciiAlphanumeric(char32_t codePoint) {
    return isAsciiAlpha(codePoint) || isAsciiDigit(codePoint);
}

constexpr bool isAsciiWhitespace(char32_t codePoint) {
    return codePoint == '\t' || codePoint == '\n' || codePoint == '\f' || codePoint == '\r' || codePoint == ' ';
}

constexpr char32_t asciiLower(char32_t codePoint) {
    return isAsciiUpperAlpha(codePoint) ? codePoint - 'A' + 'a' : codePoint;
}

// ASCII case-insensitive, as the string_view form, on UTF-16 code units (the tokenizer, the tree builder's
// attribute values): a surrogate is never A to Z, so units compare as code points would.
constexpr bool equalsIgnoringAsciiCase(std::u16string_view first, std::u16string_view second) {
    if (first.size() != second.size()) {
        return false;
    }
    for (std::size_t index = 0; index < first.size(); ++index) {
        if (asciiLower(char32_t{first[index]}) != asciiLower(char32_t{second[index]})) {
            return false;
        }
    }
    return true;
}

// https://infra.spec.whatwg.org/#strip-leading-and-trailing-ascii-whitespace
constexpr std::string_view stripAsciiWhitespace(std::string_view text) {
    while (!text.empty() && isAsciiWhitespace(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && isAsciiWhitespace(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

} // namespace base
