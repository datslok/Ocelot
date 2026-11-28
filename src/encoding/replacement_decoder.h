#pragma once

#include "encoding/decoder.h"

namespace encoding {

// The replacement decoder (https://encoding.spec.whatwg.org/#replacement-decoder), for labels such as iso-2022-kr
// and hz-gb-2312: a stream that is not empty becomes one U+FFFD and nothing else, so content in encodings that let a
// server and a browser read different text (an attack the spec names) never shows.
class ReplacementDecoder final : public Decoder {
public:
    void decode(std::span<const std::uint8_t> bytes, std::u16string& out) override;
    void finish(std::u16string& out) override;

private:
    // The spec's replacement error returned.
    bool errorReturned = false;
};

} // namespace encoding
