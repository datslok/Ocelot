#pragma once

#include "encoding/decoder.h"
#include "encoding/single_byte_indexes.h"

namespace encoding {

// A legacy single-byte decoder (https://encoding.spec.whatwg.org/#single-byte-decoder): ASCII as itself, every other
// byte through the encoding's index, a byte the index has no code point for as U+FFFD. It keeps no state.
class SingleByteDecoder final : public Decoder {
public:
    // The index must outlive the decoder; the generated ones live for the program.
    explicit SingleByteDecoder(const SingleByteIndex& index) : index(index) {}

    void decode(std::span<const std::uint8_t> bytes, std::u16string& out) override;
    void finish(std::u16string& out) override;

private:
    const SingleByteIndex& index;
};

} // namespace encoding
