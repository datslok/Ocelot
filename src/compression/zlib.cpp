#include "compression/zlib.h"

#include <algorithm>
#include <cstddef>

namespace compression {

namespace {

constexpr std::uint32_t adlerModulus = 65521;

// The most bytes before the sums must be reduced so they cannot overflow 32 bits (zlib's NMAX).
constexpr std::size_t adlerRun = 5552;

// A stored block holds at most this many bytes: its LEN field is 16 bits.
constexpr std::size_t storedBlockMax = 65535;

void appendBigEndian32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::uint8_t>(value >> shift));
    }
}

} // namespace

std::uint32_t adler32(std::span<const std::uint8_t> bytes) {
    std::uint32_t low = 1;
    std::uint32_t high = 0;
    // Reduced once a run, not once a byte: the speed zlib gets, with sums that still fit.
    while (!bytes.empty()) {
        const std::size_t run = std::min(bytes.size(), adlerRun);
        for (const std::uint8_t byte : bytes.first(run)) {
            low += byte;
            high += low;
        }
        low %= adlerModulus;
        high %= adlerModulus;
        bytes = bytes.subspan(run);
    }
    return high << 16 | low;
}

std::vector<std::uint8_t> zlibStored(std::span<const std::uint8_t> bytes) {
    std::vector<std::uint8_t> out;
    const std::size_t blocks = std::max<std::size_t>(1, (bytes.size() + storedBlockMax - 1) / storedBlockMax);
    out.reserve(2 + bytes.size() + blocks * 5 + 4);
    // RFC 1950 §2.2: CMF 0x78 (deflate, a 32 KB window); FLG 0x01 (no dictionary, fastest), chosen so that
    // CMF * 256 + FLG is a multiple of 31.
    out.push_back(0x78);
    out.push_back(0x01);
    std::span<const std::uint8_t> rest = bytes;
    do {
        const std::size_t length = std::min(rest.size(), storedBlockMax);
        const bool final = length == rest.size();
        // RFC 1951 §3.2.4: BFINAL, BTYPE 00, then LEN and NLEN (its one's complement), little-endian.
        out.push_back(final ? 0x01 : 0x00);
        const auto len = static_cast<std::uint16_t>(length);
        const auto nlen = static_cast<std::uint16_t>(~len);
        out.push_back(static_cast<std::uint8_t>(len));
        out.push_back(static_cast<std::uint8_t>(len >> 8));
        out.push_back(static_cast<std::uint8_t>(nlen));
        out.push_back(static_cast<std::uint8_t>(nlen >> 8));
        out.insert(out.end(), rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(length));
        rest = rest.subspan(length);
    } while (!rest.empty());
    appendBigEndian32(out, adler32(bytes));
    return out;
}

} // namespace compression
