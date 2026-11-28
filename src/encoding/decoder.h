#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace encoding {

// One encoding's decoder (https://encoding.spec.whatwg.org/#decoder) in the "replacement" error mode: each error
// becomes U+FFFD and decoding goes on, so it never throws on page content. Text comes out as UTF-16, what the DOM and
// JS keep (docs/research/ENCODING.md). Bytes arrive in chunks; a character split across two stays open between calls.
class Decoder {
public:
    virtual ~Decoder() = default;

    // Decodes one chunk, appending to out.
    virtual void decode(std::span<const std::uint8_t> bytes, std::u16string& out) = 0;

    // The end of the stream ("end-of-queue"): a character still open becomes U+FFFD. The decoder is then ready for a
    // new stream.
    virtual void finish(std::u16string& out) = 0;
};

} // namespace encoding
