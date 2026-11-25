#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace compression {

// RFC 1950's Adler-32 of the bytes: two sums modulo 65521, the checksum ending a zlib stream.
std::uint32_t adler32(std::span<const std::uint8_t> bytes);

// The bytes as a zlib stream (RFC 1950) of stored deflate blocks (RFC 1951 §3.2.4): valid for any reader, but not
// compressed. Real compression replaces it with phase 4's compression work (docs/research/CLOCK_HEADLESS.md).
std::vector<std::uint8_t> zlibStored(std::span<const std::uint8_t> bytes);

} // namespace compression
