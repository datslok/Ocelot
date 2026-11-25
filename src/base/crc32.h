#pragma once

#include <cstdint>
#include <span>

namespace base {

// The CRC-32 of PNG chunks, zlib's gzip and ZIP (PNG §5.3, https://www.w3.org/TR/png-3/#5CRC-algorithm): the
// reflected polynomial 0xEDB88320, starting from all ones and inverted at the end. Pass a previous result as crc to
// continue over more bytes.
std::uint32_t crc32(std::span<const std::uint8_t> bytes, std::uint32_t crc = 0);

} // namespace base
