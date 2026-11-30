#pragma once

#include <string>
#include <string_view>

namespace base {

// The spec's UTF-8 encoder (https://encoding.spec.whatwg.org/#utf-8-encoder). It takes scalar values only:
// a surrogate or a value past U+10FFFF is the caller's mistake and throws std::invalid_argument.
void appendUtf8(char32_t codePoint, std::string& out);
std::string encodeUtf8(std::u32string_view codePoints);

// UTF-16 as UTF-8, a surrogate without its partner as U+FFFD, as WebIDL converts a DOMString to a USVString
// (https://webidl.spec.whatwg.org/#dfn-obtain-unicode).
std::string encodeUtf8(std::u16string_view codeUnits);

} // namespace base
