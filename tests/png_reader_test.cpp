#include "png_reader.h"
#include "test.h"

#include "base/crc32.h"
#include "base/pixel_buffer.h"
#include "compression/zlib.h"
#include "image/png_writer.h"

#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The test-only PNG reader: what encodePng writes comes back pixel for pixel; every other kind of file, and every
// broken length and checksum, is refused with its reason.

namespace {

void appendBigEndian32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::uint8_t>(value >> shift));
    }
}

void appendChunk(std::vector<std::uint8_t>& out, std::string_view type, std::span<const std::uint8_t> data) {
    appendBigEndian32(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t typeStart = out.size();
    out.insert(out.end(), type.begin(), type.end());
    out.insert(out.end(), data.begin(), data.end());
    appendBigEndian32(out, base::crc32(std::span(out).subspan(typeStart)));
}

std::vector<std::uint8_t> header(std::uint32_t width, std::uint32_t height, std::uint8_t colourType = 2,
                                 std::uint8_t interlace = 0) {
    std::vector<std::uint8_t> data;
    appendBigEndian32(data, width);
    appendBigEndian32(data, height);
    data.insert(data.end(), {8, colourType, 0, 0, interlace});
    return data;
}

// A PNG built by hand with valid CRCs, so each test breaks only what it means to.
std::vector<std::uint8_t> pngOf(const std::vector<std::uint8_t>& ihdr, const std::vector<std::uint8_t>& idat) {
    std::vector<std::uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    appendChunk(png, "IHDR", ihdr);
    appendChunk(png, "IDAT", idat);
    appendChunk(png, "IEND", {});
    return png;
}

// One 1 × 1 red pixel's row: filter 0, then red, green, blue; and the same row marked with filter 1 (Sub).
const std::vector<std::uint8_t> redRow = {0, 255, 0, 0};
const std::vector<std::uint8_t> filteredRow = {1, 255, 0, 0};

base::PixelBuffer colourful(int width, int height) {
    base::PixelBuffer picture(width, height);
    for (int y = 0; y < height; ++y) {
        const auto pixels = picture.changeRow(0, y, width);
        for (int x = 0; x < width; ++x) {
            pixels[x] = base::rgb(static_cast<std::uint8_t>(x * 7), static_cast<std::uint8_t>(y * 13),
                                  static_cast<std::uint8_t>(x * y));
        }
    }
    return picture;
}

bool samePixels(const base::PixelBuffer& first, const base::PixelBuffer& second) {
    if (first.width() != second.width() || first.height() != second.height()) {
        return false;
    }
    for (int y = 0; y < first.height(); ++y) {
        const auto a = first.row(y);
        const auto b = second.row(y);
        if (!std::equal(a.begin(), a.end(), b.begin())) {
            return false;
        }
    }
    return true;
}

// The reader's error for the file, or "read" when it was read.
std::string errorOf(const std::vector<std::uint8_t>& file) {
    const auto picture = test::readOurPng(file);
    return picture ? "read" : picture.error();
}

bool refusedFor(const std::vector<std::uint8_t>& file, std::string_view reason) {
    const std::string error = errorOf(file);
    if (error.find(reason) == std::string::npos) {
        test::recordFailure(__FILE__, __LINE__, "expected \"" + std::string(reason) + "\", got \"" + error + "\"");
        return false;
    }
    return true;
}

} // namespace

// 200 × 120 is 72120 bytes of rows: two stored blocks.
TEST(pngReaderReadsWhatEncodePngWrites) {
    for (const auto& [width, height] : std::vector<std::pair<int, int>>{{1, 1}, {3, 2}, {200, 120}}) {
        const base::PixelBuffer picture = colourful(width, height);
        const auto read = test::readOurPng(image::encodePng(picture));
        CHECK(read.has_value());
        CHECK(read && samePixels(*read, picture));
    }
}

TEST(pngReaderReadsAHandBuiltPng) {
    const auto read = test::readOurPng(pngOf(header(1, 1), compression::zlibStored(redRow)));
    CHECK(read.has_value());
    CHECK(read && read->pixel(0, 0) == base::rgb(255, 0, 0));
}

TEST(pngReaderRefusesBrokenChunks) {
    const std::vector<std::uint8_t> good = pngOf(header(1, 1), compression::zlibStored(redRow));
    std::vector<std::uint8_t> badSignature = good;
    badSignature[1] = 'Q';
    CHECK(refusedFor(badSignature, "signature"));

    std::vector<std::uint8_t> flipped = good;
    flipped[20] ^= 1;
    CHECK(refusedFor(flipped, "CRC"));

    CHECK(refusedFor(std::vector<std::uint8_t>(good.begin(), good.end() - 1), "cut short"));
    std::vector<std::uint8_t> tooLong = good;
    tooLong[8 + 3] = 200;
    CHECK(refusedFor(tooLong, "past the file's end"));
    std::vector<std::uint8_t> trailing = good;
    trailing.push_back(0);
    CHECK(refusedFor(trailing, "after IEND"));
}

TEST(pngReaderRefusesOtherKindsOfPng) {
    const std::vector<std::uint8_t> rows = compression::zlibStored(redRow);
    CHECK(refusedFor(pngOf(header(1, 1, 6), rows), "8-bit RGB"));
    CHECK(refusedFor(pngOf(header(1, 1, 2, 1), rows), "8-bit RGB"));
    CHECK(refusedFor(pngOf(header(0, 1), rows), "size"));
    CHECK(refusedFor(pngOf(std::vector<std::uint8_t>(12, 0), rows), "IHDR"));
    CHECK(refusedFor(pngOf(header(1, 1), compression::zlibStored(filteredRow)), "filter"));
    CHECK(refusedFor(pngOf(header(2, 1), rows), "bytes of rows"));
    const std::vector<std::uint8_t> twoRows = {0, 255, 0, 0, 0, 255, 0, 0};
    CHECK(refusedFor(pngOf(header(1, 1), compression::zlibStored(twoRows)), "bytes of rows"));
}

// Each byte of the zlib stream broken in turn: header, block type, LEN against NLEN, the end, the Adler-32.
TEST(pngReaderRefusesBrokenZlib) {
    const std::vector<std::uint8_t> rows = compression::zlibStored(redRow);
    std::vector<std::uint8_t> notZlib = rows;
    notZlib[0] = 0x79;
    CHECK(refusedFor(pngOf(header(1, 1), notZlib), "zlib"));

    std::vector<std::uint8_t> compressed = rows;
    compressed[2] = 0x03;
    CHECK(refusedFor(pngOf(header(1, 1), compressed), "compressed"));

    std::vector<std::uint8_t> disagreeing = rows;
    disagreeing[5] ^= 1;
    CHECK(refusedFor(pngOf(header(1, 1), disagreeing), "LEN and NLEN"));

    std::vector<std::uint8_t> pastEnd = rows;
    pastEnd[3] = 20;
    pastEnd[5] = static_cast<std::uint8_t>(~20);
    CHECK(refusedFor(pngOf(header(1, 1), pastEnd), "past the stream's end"));

    std::vector<std::uint8_t> badChecksum = rows;
    badChecksum.back() ^= 1;
    CHECK(refusedFor(pngOf(header(1, 1), badChecksum), "Adler-32"));

    std::vector<std::uint8_t> noFinalBlock = rows;
    noFinalBlock[2] = 0x00;
    CHECK(refusedFor(pngOf(header(1, 1), noFinalBlock), "cut short"));
}
