#include "test.h"

#include "base/pixel_buffer.h"
#include "base/rect.h"
#include "image/png_writer.h"

#include <cstdint>
#include <stdexcept>
#include <vector>

namespace {

bool encodeThrows(const base::PixelBuffer& buffer) {
    try {
        image::encodePng(buffer);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

std::uint32_t bigEndian32(const std::vector<std::uint8_t>& bytes, std::size_t at) {
    return std::uint32_t{bytes[at]} << 24 | std::uint32_t{bytes[at + 1]} << 16 | std::uint32_t{bytes[at + 2]} << 8 |
           bytes[at + 3];
}

} // namespace

// The expected bytes were made by Python's zlib and struct (zlib level 0 writes the same stored blocks), so this
// checks the writer against a second implementation, byte for byte.
TEST(pngOfTwoPixels) {
    base::PixelBuffer buffer(2, 1);
    buffer.fill(base::Rect{.x = 0, .y = 0, .width = 1, .height = 1}, base::rgb(255, 0, 0));
    buffer.fill(base::Rect{.x = 1, .y = 0, .width = 1, .height = 1}, base::rgb(0, 0, 255));
    const std::vector<std::uint8_t> expected = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44,
        0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x08, 0x02, 0x00, 0x00, 0x00, 0x7B,
        0x40, 0xE8, 0xDD, 0x00, 0x00, 0x00, 0x12, 0x49, 0x44, 0x41, 0x54, 0x78, 0x01, 0x01, 0x07,
        0x00, 0xF8, 0xFF, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x07, 0x00, 0x01, 0xFF, 0x55,
        0x36, 0xBA, 0xC7, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
    CHECK_EQUAL(image::encodePng(buffer), expected);
}

// Rows run top to bottom, each led by its filter byte; the size is in the header.
TEST(pngRowsAndSize) {
    base::PixelBuffer buffer(3, 2);
    buffer.fill(base::Rect{.x = 0, .y = 1, .width = 3, .height = 1}, base::rgb(1, 2, 3));
    const std::vector<std::uint8_t> png = image::encodePng(buffer);
    CHECK_EQUAL(bigEndian32(png, 16), 3u);
    CHECK_EQUAL(bigEndian32(png, 20), 2u);
    // IDAT's data starts at 41: the zlib header (2) and the block's header (5) come before the rows.
    const std::size_t rows = 41 + 2 + 5;
    const std::vector<std::uint8_t> raw(png.begin() + rows, png.begin() + rows + 2 * (1 + 3 * 3));
    CHECK_EQUAL(raw, (std::vector<std::uint8_t>{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 1, 2, 3, 1, 2, 3}));
}

// PNG has no empty images (PNG §11.2.1: width and height are at least 1).
TEST(pngOfNothingIsRefused) {
    CHECK(encodeThrows(base::PixelBuffer(0, 0)));
    CHECK(encodeThrows(base::PixelBuffer(4, 0)));
}
