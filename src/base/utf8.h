#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace base {

// The WHATWG Encoding spec's UTF-8 decoder (https://encoding.spec.whatwg.org/#utf-8-decoder). Bytes arrive in
// chunks, so a sequence split across two chunks is kept open between calls. Broken bytes become U+FFFD, one per
// maximal subpart as the spec says, and decoding goes on: it never throws on page content.
class Utf8Decoder {
public:
    // Decodes one chunk, appending its code points to out. A sequence the chunk ends inside stays open.
    void decode(std::span<const std::uint8_t> bytes, std::u32string& out);

    // The end of the stream: a sequence still open becomes one U+FFFD.
    void finish(std::u32string& out);

private:
    // The spec's UTF-8 code point, bytes seen, bytes needed, lower boundary and upper boundary.
    char32_t codePoint = 0;
    int bytesSeen = 0;
    int bytesNeeded = 0;
    std::uint8_t lowerBoundary = 0x80;
    std::uint8_t upperBoundary = 0xBF;
};

// A whole buffer at once: decode then finish.
std::u32string decodeUtf8(std::span<const std::uint8_t> bytes);

// The spec's UTF-8 encoder (https://encoding.spec.whatwg.org/#utf-8-encoder). It takes scalar values only:
// a surrogate or a value past U+10FFFF is the caller's mistake and throws std::invalid_argument.
void appendUtf8(char32_t codePoint, std::string& out);
std::string encodeUtf8(std::u32string_view codePoints);

} // namespace base
