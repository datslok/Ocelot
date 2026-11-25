#include "test.h"

#include "base/crc32.h"
#include "compression/zlib.h"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace {

std::span<const std::uint8_t> bytesOf(std::string_view text) {
    return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

} // namespace

// "123456789" is the check value every CRC-32 description gives; IEND is the chunk every PNG ends with.
TEST(crc32KnownValues) {
    CHECK_EQUAL(base::crc32(bytesOf("")), 0u);
    CHECK_EQUAL(base::crc32(bytesOf("123456789")), 0xCBF43926u);
    CHECK_EQUAL(base::crc32(bytesOf("IEND")), 0xAE426082u);
}

TEST(crc32InPiecesIsTheWhole) {
    const std::uint32_t first = base::crc32(bytesOf("12345"));
    CHECK_EQUAL(base::crc32(bytesOf("6789"), first), 0xCBF43926u);
}

// RFC 1950's Adler-32; "Wikipedia" is the worked example in its Wikipedia article.
TEST(adler32KnownValues) {
    CHECK_EQUAL(compression::adler32(bytesOf("")), 1u);
    CHECK_EQUAL(compression::adler32(bytesOf("Wikipedia")), 0x11E60398u);
}

// Adler-32 takes its sums modulo 65521 only every few thousand bytes, for speed; a long run checks that (the
// expected value from Python's zlib).
TEST(adler32OfALongRun) {
    const std::vector<std::uint8_t> ones(100000, 0xFF);
    CHECK_EQUAL(compression::adler32(ones), 0x149A302Cu);
}

TEST(zlibStoredEmpty) {
    CHECK_EQUAL(compression::zlibStored({}),
                (std::vector<std::uint8_t>{0x78, 0x01, 0x01, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x01}));
}

TEST(zlibStoredSmall) {
    CHECK_EQUAL(
        compression::zlibStored(bytesOf("abc")),
        (std::vector<std::uint8_t>{0x78, 0x01, 0x01, 0x03, 0x00, 0xFC, 0xFF, 'a', 'b', 'c', 0x02, 0x4D, 0x01, 0x27}));
}

// Past 65535 bytes the data is split into blocks, only the last one marked final.
TEST(zlibStoredSplitsIntoBlocks) {
    const std::vector<std::uint8_t> data(65536, 7);
    const std::vector<std::uint8_t> stream = compression::zlibStored(data);
    REQUIRE_EQUAL(stream.size(), 2u + (5u + 65535u) + (5u + 1u) + 4u);
    CHECK_EQUAL(stream[2], 0x00);
    CHECK_EQUAL(stream[3], 0xFF);
    CHECK_EQUAL(stream[4], 0xFF);
    CHECK_EQUAL(stream[5], 0x00);
    CHECK_EQUAL(stream[6], 0x00);
    const std::size_t second = 2 + 5 + 65535;
    CHECK_EQUAL(stream[second], 0x01);
    CHECK_EQUAL(stream[second + 1], 0x01);
    CHECK_EQUAL(stream[second + 2], 0x00);
    CHECK_EQUAL(stream[second + 3], 0xFE);
    CHECK_EQUAL(stream[second + 4], 0xFF);
}
