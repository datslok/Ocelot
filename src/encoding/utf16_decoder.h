#pragma once

#include "encoding/decoder.h"

#include <optional>

namespace encoding {

// The shared UTF-16 decoder (https://encoding.spec.whatwg.org/#shared-utf-16-decoder), for UTF-16BE and UTF-16LE.
// The text comes out as the same code units, a lone surrogate as U+FFFD.
class Utf16Decoder final : public Decoder {
public:
    explicit Utf16Decoder(bool isBigEndian) : isBigEndian(isBigEndian) {}

    void decode(std::span<const std::uint8_t> bytes, std::u16string& out) override;
    void finish(std::u16string& out) override;

private:
    void takeCodeUnit(char16_t codeUnit, std::u16string& out);

    // The spec's UTF-16 leading byte, UTF-16 leading surrogate and is UTF-16BE decoder.
    std::optional<std::uint8_t> leadingByte;
    std::optional<char16_t> leadingSurrogate;
    bool isBigEndian = false;
};

} // namespace encoding
