#pragma once

#include "encoding/decoder.h"

namespace encoding {

// The x-user-defined decoder (https://encoding.spec.whatwg.org/#x-user-defined-decoder): ASCII as itself, every other
// byte into the Private Use Area at U+F780 + byte - 0x80, so scripts reading binary data as text get every byte back.
class XUserDefinedDecoder final : public Decoder {
public:
    void decode(std::span<const std::uint8_t> bytes, std::u16string& out) override;
    void finish(std::u16string& out) override;
};

} // namespace encoding
