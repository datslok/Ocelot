#pragma once

#include "encoding/decoder.h"
#include "encoding/encodings.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace encoding {

// A new decoder for the encoding (https://encoding.spec.whatwg.org/#get-a-decoder), in the "replacement" error mode.
std::unique_ptr<Decoder> makeDecoder(Encoding encoding);

// https://encoding.spec.whatwg.org/#decode: a whole buffer in the fallback encoding, unless it starts with a byte
// order mark, which wins and is dropped.
std::u16string decode(std::span<const std::uint8_t> bytes, Encoding fallback);

} // namespace encoding
