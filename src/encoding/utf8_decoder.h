#pragma once

#include "encoding/decoder.h"

#include <cstdint>
#include <span>
#include <string>

namespace encoding {

// The UTF-8 decoder (https://encoding.spec.whatwg.org/#utf-8-decoder). Broken bytes become U+FFFD, one per maximal
// subpart, as the spec and the Unicode Standard ask.
class Utf8Decoder final : public Decoder {
public:
    void decode(std::span<const std::uint8_t> bytes, std::u16string& out) override;
    void finish(std::u16string& out) override;

private:
    friend bool isUtf8(std::span<const std::uint8_t> bytes);

    // The handler over a chunk, shared by decoding and isUtf8: onCodePoint(char32_t) for each scalar value decoded,
    // onError() for each error.
    template <typename OnCodePoint, typename OnError>
    void handle(std::span<const std::uint8_t> bytes, OnCodePoint onCodePoint, OnError onError);

    // The spec's UTF-8 code point, bytes seen, bytes needed, lower boundary and upper boundary.
    char32_t codePoint = 0;
    int bytesSeen = 0;
    int bytesNeeded = 0;
    std::uint8_t lowerBoundary = 0x80;
    std::uint8_t upperBoundary = 0xBF;
};

// https://encoding.spec.whatwg.org/#utf-8-decode: a whole buffer, a leading UTF-8 byte order mark dropped.
std::u16string utf8Decode(std::span<const std::uint8_t> bytes);

// https://encoding.spec.whatwg.org/#utf-8-decode-without-bom: a whole buffer, a byte order mark kept as U+FEFF.
std::u16string utf8DecodeWithoutBom(std::span<const std::uint8_t> bytes);

// Whether a whole buffer decodes as UTF-8 without one error, a sequence cut short by its end included. Nothing is
// written, so checking a page costs no copy of it.
bool isUtf8(std::span<const std::uint8_t> bytes);

} // namespace encoding
